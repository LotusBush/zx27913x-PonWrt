// SPDX-License-Identifier: GPL-2.0-only
/*
 * zx-pon-calibrate: program Semtech GN28L95 BOSA from the OEM ASCII LUTs
 * stored in the read-only SKD848 "wlan" JFFS2 partition (GN28L95_datas/).
 *
 * Extracted from ZWRT package/zte/zte-core/src/pon_calibrate.c
 * (program_gn28l95_ascii, bobtest write_all_datas_to_GN28L95), stripped of
 * ZWRT-specific /dev/zte-pon and UCI dependencies. Runs before kmodloader
 * loads zx279131-xpon so the calibration is in place at BOSA probe time.
 */
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <linux/i2c-dev.h>
#include <linux/i2c.h>

#define BOSA_ADDR 0x51U

static void calib_usleep(unsigned int us)
{
	struct timespec ts = {
		.tv_sec = us / 1000000U,
		.tv_nsec = (long)(us % 1000000U) * 1000L,
	};
	nanosleep(&ts, NULL);
}

static int bosa_write_delay(int fd, uint8_t reg, uint8_t val,
			    unsigned int delay_us, uint32_t *wrote_cnt)
{
	uint8_t buf[2] = { reg, val };
	struct i2c_msg msg = { .addr = BOSA_ADDR, .flags = 0, .len = 2, .buf = buf };
	struct i2c_rdwr_ioctl_data rdwr = { .msgs = &msg, .nmsgs = 1 };
	int rc = -EIO;

	for (int t = 0; t < 3; t++) {
		if (ioctl(fd, I2C_RDWR, &rdwr) >= 0) {
			rc = 0;
			break;
		}
		rc = -errno;
		calib_usleep(1000);
	}
	if (rc == 0) {
		if (wrote_cnt)
			(*wrote_cnt)++;
		if (delay_us > 0)
			calib_usleep(delay_us);
	}
	return rc;
}

static int bosa_select_page(int fd, uint8_t page, unsigned int delay_us)
{
	return bosa_write_delay(fd, 0x7fU, page, delay_us, NULL);
}

static int bosa_unlock_ff(int fd)
{
	int rc = 0;
	for (int r = 0x7b; r <= 0x7e && !rc; r++)
		rc = bosa_write_delay(fd, (uint8_t)r, 0xffU, 3000U, NULL);
	return rc;
}

static bool file_exists_nonempty(const char *dir, const char *rel_name,
				 char *out_path, size_t out_sz)
{
	char full[512];
	struct stat sb;

	if (!dir || !*dir || !rel_name || !*rel_name)
		return false;
	snprintf(full, sizeof(full), "%s/%s", dir, rel_name);
	if (stat(full, &sb) != 0 || !S_ISREG(sb.st_mode) || sb.st_size <= 0)
		return false;
	if (out_path && out_sz > 0)
		snprintf(out_path, out_sz, "%s", full);
	return true;
}

static bool parse_hex_token_byte(const char *tok, uint8_t *out)
{
	if (!tok || !*tok)
		return false;
	while (*tok && isspace((unsigned char)*tok))
		tok++;
	if (*tok == '"' || *tok == '\'')
		tok++;
	if (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X'))
		tok += 2;
	if (!isxdigit((unsigned char)tok[0]))
		return false;
	char *end = NULL;
	unsigned long v = strtoul(tok, &end, 16);
	if (!end || v > 0xffUL)
		return false;
	while (*end && isspace((unsigned char)*end))
		end++;
	if (*end == '"' || *end == '\'')
		end++;
	while (*end && isspace((unsigned char)*end))
		end++;
	if (*end != '\0' && *end != ',' && *end != ';' && *end != '#')
		return false;
	*out = (uint8_t)v;
	return true;
}

static int load_ascii_reg_table(const char *path, uint8_t start_reg,
				uint8_t end_reg, uint8_t vals[256], bool present[256])
{
	FILE *fp = fopen(path, "r");
	char line[256];
	unsigned int seq_idx = 0;
	unsigned int max_len = (unsigned int)end_reg - (unsigned int)start_reg + 1U;

	memset(vals, 0, 256);
	memset(present, 0, 256 * sizeof(bool));
	if (!fp)
		return -errno;

	while (fgets(line, sizeof(line), fp)) {
		char *p = line;
		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p || *p == '#' || *p == ';' || *p == '/' || *p == '[')
			continue;

		char *save = NULL;
		char *t1 = strtok_r(p, " \t:=\r\n", &save);
		char *t2 = strtok_r(NULL, " \t:=\r\n", &save);
		if (!t1)
			continue;

		unsigned int reg_u = 0;
		uint8_t val = 0;
		if (t2) {
			if (!parse_hex_token_byte(t2, &val))
				continue;
			if (seq_idx >= max_len)
				continue;
			reg_u = (unsigned int)start_reg + seq_idx;
			seq_idx++;
		} else if (parse_hex_token_byte(t1, &val)) {
			if (seq_idx >= max_len)
				continue;
			reg_u = (unsigned int)start_reg + seq_idx;
			seq_idx++;
		} else {
			continue;
		}
		if (reg_u < start_reg || reg_u > end_reg)
			continue;
		vals[reg_u] = val;
		present[reg_u] = true;
	}
	fclose(fp);
	return 0;
}

/* Per ZWRT bobtest write_all_datas_to_GN28L95 @ 0x11664..0x117f8 */
static int program_gn28l95_ascii(int fd, const char *base_dir, uint32_t *wrote_out)
{
	int rc = bosa_unlock_ff(fd);
	static const struct {
		uint8_t page;
		uint8_t start_reg;
		uint8_t end_reg;
		const char *c1;
		const char *c2;
	} tbls[] = {
		{ 0x00U, 0x00U, 0x7aU, "A2_Lower.txt",       NULL },
		{ 0x04U, 0x80U, 0xffU, "Bias_LUT.txt",       NULL },
		{ 0x05U, 0x80U, 0xffU, "Modualtion_LUT.txt", "Modulation_LUT.txt" },
		{ 0x06U, 0xc0U, 0xffU, "APD_LUT.txt",        "apd_LUT.txt" },
		{ 0x02U, 0x80U, 0xffU, "A2_Table_2.txt",     "Table_02.txt" },
	};

	for (size_t i = 0; i < sizeof(tbls) / sizeof(tbls[0]) && !rc; i++) {
		char fp[512];
		if (!file_exists_nonempty(base_dir, tbls[i].c1, fp, sizeof(fp)) &&
		    (!tbls[i].c2 ||
		     !file_exists_nonempty(base_dir, tbls[i].c2, fp, sizeof(fp))))
			continue;
		uint8_t vals[256];
		bool pres[256];
		if (load_ascii_reg_table(fp, tbls[i].start_reg, tbls[i].end_reg,
					 vals, pres) < 0)
			continue;
		rc = bosa_select_page(fd, tbls[i].page, 5000U);
		for (int r = tbls[i].start_reg; r <= tbls[i].end_reg && !rc; r++) {
			if (!pres[r])
				continue;
			rc = bosa_write_delay(fd, (uint8_t)r, vals[r], 3000U, wrote_out);
		}
	}
	if (!rc && *wrote_out == 0U) {
		fprintf(stderr, "zx-pon-calibrate: parsed 0 bytes from %s\n", base_dir);
		return -ENODATA;
	}
	/* Restore page 0 so the kernel BOSA DDM reader (page 0) stays in sync */
	if (!rc)
		(void)bosa_select_page(fd, 0x00U, 20000U);
	return rc;
}

int main(int argc, char **argv)
{
	const char *mtd = "mtd:wlan";
	const char *data_dir = "GN28L95_datas";
	int bus = 0;
	bool force = false;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--force"))
			force = true;
		else if (!strcmp(argv[i], "--bus") && i + 1 < argc)
			bus = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--mtd") && i + 1 < argc)
			mtd = argv[++i];
		else if (!strcmp(argv[i], "--dir") && i + 1 < argc)
			data_dir = argv[++i];
	}

	char mnt[64];
	snprintf(mnt, sizeof(mnt), "/tmp/zx-pon-cal.%d", (int)getpid());
	if (mkdir(mnt, 0755) != 0) {
		fprintf(stderr, "zx-pon-calibrate: mkdir %s: %s\n", mnt, strerror(errno));
		return 1;
	}
	if (mount(mtd, mnt, "jffs2", MS_RDONLY, NULL) != 0) {
		fprintf(stderr, "zx-pon-calibrate: mount %s: %s\n", mtd, strerror(errno));
		rmdir(mnt);
		return 1;
	}

	char base[512];
	snprintf(base, sizeof(base), "%s/%s", mnt, data_dir);
	char probe[512];
	if (!file_exists_nonempty(base, "A2_Lower.txt", probe, sizeof(probe))) {
		fprintf(stderr, "zx-pon-calibrate: no A2_Lower.txt in %s\n", base);
		umount(mnt);
		rmdir(mnt);
		return 1;
	}

	char dev[32];
	snprintf(dev, sizeof(dev), "/dev/i2c-%d", bus);
	int fd = open(dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "zx-pon-calibrate: open %s: %s\n", dev, strerror(errno));
		umount(mnt);
		rmdir(mnt);
		return 1;
	}

	uint32_t wrote = 0;
	int rc = program_gn28l95_ascii(fd, base, &wrote);
	(void)force;
	close(fd);
	umount(mnt);
	rmdir(mnt);

	if (rc) {
		fprintf(stderr, "zx-pon-calibrate: GN28L95 calibration failed (rc=%d)\n", rc);
		return 1;
	}
	printf("zx-pon-calibrate: GN28L95 programmed %u registers from %s\n", wrote, base);
	return 0;
}
