#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define GPT_SIGNATURE       "EFI PART"

#define OFF_HEADER_SIZE     12
#define OFF_HEADER_CRC      16
#define OFF_MY_LBA          24
#define OFF_ALTERNATE_LBA   32

static uint32_t crc32_table[256];

static void crc32_init(void)
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;

        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);

        crc32_table[i] = c;
    }
}

static uint32_t crc32_compute(const void *data, size_t len)
{
    const uint8_t *p = data;
    uint32_t c = 0xFFFFFFFFu;

    while (len--)
        c = crc32_table[(c ^ *p++) & 0xFF] ^ (c >> 8);

    return c ^ 0xFFFFFFFFu;
}

static uint32_t get_le32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t get_le64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void     put_le32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "not LE host"
#endif

static int read_block(int fd, unsigned int block_size, uint64_t lba, uint8_t *buf)
{
    off_t off = (off_t)lba * (off_t)block_size;

    if (lseek(fd, off, SEEK_SET) != off) {
        fprintf(stderr, "seek to LBA %llu failed: %s\n",
                (unsigned long long)lba, strerror(errno));
        return -1;
    }

    ssize_t got = read(fd, buf, block_size);
    if (got != (ssize_t)block_size) {
        fprintf(stderr, "read at LBA %llu returned %zd: %s\n",
                (unsigned long long)lba, got, strerror(errno));
        return -1;
    }

    return 0;
}

static int write_block(int fd, unsigned int block_size, uint64_t lba, const uint8_t *buf)
{
    off_t off = (off_t)lba * (off_t)block_size;

    if (lseek(fd, off, SEEK_SET) != off) {
        fprintf(stderr, "seek to LBA %llu failed: %s\n",
                (unsigned long long)lba, strerror(errno));
        return -1;
    }

    ssize_t put = write(fd, buf, block_size);
    if (put != (ssize_t)block_size) {
        fprintf(stderr, "write at LBA %llu returned %zd: %s\n",
                (unsigned long long)lba, put, strerror(errno));
        return -1;
    }

    return 0;
}

static int load_verify_header(const uint8_t *block, uint64_t lba, uint32_t *header_size_out,
                   uint64_t *alternate_lba_out)
{
    if (memcmp(block, GPT_SIGNATURE, 8) != 0) {
        fprintf(stderr, "Bad signature!\n");
        return -1;
    }

    uint32_t header_size = get_le32(block + OFF_HEADER_SIZE);
    uint32_t stored_crc = get_le32(block + OFF_HEADER_CRC);
    uint64_t my_lba = get_le64(block + OFF_MY_LBA);
    uint64_t alt_lba = get_le64(block + OFF_ALTERNATE_LBA);

    printf("%s GPT header: header_size=%u stored_crc=0x%08X my_lba=%llu alt_lba=%llu\n",
           ((unsigned long long)lba == 1) ? "Primary" : "Backup", header_size, stored_crc,
           (unsigned long long)my_lba, (unsigned long long)alt_lba);

    if (header_size != 92 && header_size != 512) {
        fprintf(stderr, "Bad header size %u!\n", header_size);
        return -1;
    }

    uint8_t *probe = malloc(header_size);
    if (probe == NULL) {
        fprintf(stderr, "out of memory\n");
        return -1;
    }

    memcpy(probe, block, header_size);
    put_le32(probe + OFF_HEADER_CRC, 0);

    uint32_t actual = crc32_compute(probe, header_size);
    free(probe);

    if (actual != stored_crc) {
        fprintf(stderr, "CRC Mismatch Calc=0x%08X Stored=0x%08X!\n", actual, stored_crc);
        return -1;
    }

    if (header_size_out != NULL)
        *header_size_out = header_size;

    if (alternate_lba_out != NULL)
        *alternate_lba_out = alt_lba;

    return 0;
}

static void fix_header(uint8_t *block)
{
    put_le32(block + OFF_HEADER_SIZE, 92);
    put_le32(block + OFF_HEADER_CRC, 0);
    put_le32(block + OFF_HEADER_CRC, crc32_compute(block, 92));
}

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s <device>\n"
            "\n"
            "To return to the stock partition table, reflash the PIT.\n",
            argv0);
}

int main(int argc, char **argv)
{
    const char *device = NULL;

    printf("fixgpt 1.0\n");

    crc32_init();

    for (int i = 1; i < argc; i++) {
        if (argv[i] && device == NULL) {
            device = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    if (device == NULL) {
        usage(argv[0]);
        return 2;
    }

    int fd = open(device, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "cannot open %s: %s\n", device, strerror(errno));
        return 1;
    }

    int sector_size = 0;
    if (ioctl(fd, BLKSSZGET, &sector_size) < 0) {
        fprintf(stderr, "cannot get logical sector size for %s: %s\n",
                device, strerror(errno));
        close(fd);
        return 1;
    }

    if (sector_size < 512 || (sector_size & (sector_size - 1)) != 0) {
        fprintf(stderr, "invalid logical sector size %d\n", sector_size);
        close(fd);
        return 1;
    }

    unsigned int block_size = (unsigned int)sector_size;
    printf("Logical sector size: %u bytes\n", block_size);

    uint8_t *primary = malloc(block_size);
    uint8_t *backup  = malloc(block_size);

    if (primary == NULL || backup == NULL) {
        fprintf(stderr, "out of memory\n");
        free(primary);
        free(backup);
        close(fd);
        return 1;
    }

    int rc = 1;
    uint32_t header_size = 0;
    uint64_t alternate_lba = 0;

    if (read_block(fd, block_size, 1, primary) != 0)
        goto out;

    printf("before:\n");

    if (load_verify_header(primary, 1, &header_size, &alternate_lba) != 0)
        goto out;

    if (read_block(fd, block_size, alternate_lba, backup) != 0)
        goto out;

    if (load_verify_header(backup, alternate_lba, NULL, NULL) != 0)
        goto out;

    if (header_size == 92) {
        printf("\nheader_size is already %u, nothing to do.\n", 92);
        rc = 0;
        goto out;
    }

    printf("Fixing headers...\n");

    fix_header(primary);
    fix_header(backup);

    printf("Writing fixed headers...\n");

    if (write_block(fd, block_size, 1, primary) != 0)
        goto out;

    if (write_block(fd, block_size, alternate_lba, backup) != 0)
        goto out;

    fsync(fd);

    printf("Done.\n\n");

    printf("after:\n");

    if (read_block(fd, block_size, 1, primary) != 0)
        goto out;

    if (load_verify_header(primary, 1, NULL, NULL) != 0)
        goto out;

    if (read_block(fd, block_size, alternate_lba, backup) != 0)
        goto out;

    if (load_verify_header(backup, alternate_lba, NULL, NULL) != 0)
        goto out;

    rc = 0;

out:
    free(primary);
    free(backup);
    close(fd);

    return rc;
}
