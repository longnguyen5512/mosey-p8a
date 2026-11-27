#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Patch servicemanager's VINTF hasAidlInstance helper so that ONLY
 * "com.google.pixel.moseyservice" (29 chars, prefix "com.goog") is treated
 * as declared when not in the boot-time VINTF cache, leaving all other
 * HAL checks (such as IAllocator) untouched.
 *
 * Original at func_start + 0x3c:
 *   +0x3c: bl   hasAidlInstance@plt
 *   +0x40: mov  w19, w0
 *   +0x44: tbz  w0, #0, +0x68 (ret_check)
 *   +0x48..+0xa8: __android_log_print("Found ...") [24 insns = 96 bytes]
 *   +0xac: ret_check
 */

static pid_t find_servicemanager_pid(void) {
    FILE *fp = popen("pidof servicemanager", "r");
    if (!fp) return -1;
    char buf[64] = {0};
    pid_t pid = -1;
    if (fgets(buf, sizeof(buf), fp)) {
        pid = (pid_t)atoi(buf);
    }
    pclose(fp);
    return pid > 0 ? pid : -1;
}

static int find_exec_region(pid_t pid, uint64_t *start_out, uint64_t *end_out) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, "/system/bin/servicemanager") && strstr(line, "r-xp")) {
            uint64_t s = 0, e = 0;
            if (sscanf(line, "%lx-%lx", &s, &e) == 2) {
                *start_out = s;
                *end_out = e;
                fclose(fp);
                return 0;
            }
        }
    }
    fclose(fp);
    return -1;
}

int main(void) {
    pid_t pid = find_servicemanager_pid();
    if (pid < 0) {
        fprintf(stderr, "mosey_vintf_patch: servicemanager not found\n");
        return 1;
    }

    uint64_t start = 0, end = 0;
    if (find_exec_region(pid, &start, &end) != 0 || end <= start) {
        fprintf(stderr, "mosey_vintf_patch: failed to find servicemanager r-xp map\n");
        return 1;
    }

    size_t len = (size_t)(end - start);
    if (len > 4 * 1024 * 1024) {
        fprintf(stderr, "mosey_vintf_patch: unexpected region size %zu\n", len);
        return 1;
    }

    char mem_path[64];
    snprintf(mem_path, sizeof(mem_path), "/proc/%d/mem", pid);
    int fd = open(mem_path, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "mosey_vintf_patch: open(%s) failed: %s\n", mem_path, strerror(errno));
        return 1;
    }

    uint8_t *buf = malloc(len);
    if (!buf) {
        close(fd);
        return 1;
    }

    if (pread(fd, buf, len, (off_t)start) != (ssize_t)len) {
        fprintf(stderr, "mosey_vintf_patch: pread failed: %s\n", strerror(errno));
        free(buf);
        close(fd);
        return 1;
    }

    uint64_t bl_addr = 0;
    uint32_t saved_bl = 0;
    int already_patched = 0;
    for (size_t off = 0; off + 32 <= len; off += 4) {
        uint32_t i0, i1, i2, i3, i4, i5, i6;
        memcpy(&i0, buf + off + 0, 4);
        memcpy(&i1, buf + off + 4, 4);
        memcpy(&i2, buf + off + 8, 4);
        memcpy(&i3, buf + off + 12, 4);
        memcpy(&i4, buf + off + 16, 4);
        memcpy(&i5, buf + off + 20, 4);
        memcpy(&i6, buf + off + 24, 4);

        if (i0 == 0xf9400020 && i1 == 0xf94006a1 && i2 == 0x91006022 && i3 == 0x9100c023 && i5 == 0x2a0003f3) {
            if ((i4 & 0xfc000000) == 0x94000000 && i6 == 0x35000340) {
                already_patched = 1;
                bl_addr = start + off + 16;
                break;
            }
            if ((i4 & 0xfc000000) == 0x94000000 && (i6 & 0xff00001f) == 0x36000000) {
                bl_addr = start + off + 16;
                saved_bl = i4;
                break;
            }
        }
    }

    free(buf);

    if (already_patched) {
        printf("mosey_vintf_patch: already patched (filtered) at 0x%lx\n", (unsigned long)bl_addr);
        close(fd);
        return 0;
    }

    if (!bl_addr) {
        fprintf(stderr, "mosey_vintf_patch: pattern not found in servicemanager\n");
        close(fd);
        return 1;
    }

    /*
     * Relative to bl_addr (0x134e8):
     *   +0x00 (0x134e8): saved_bl (bl hasAidlInstance)
     *   +0x04 (0x134ec): 0x2a0003f3  mov w19, w0
     *   +0x08 (0x134f0): 0x35000340  cbnz w0, +0x68 (0x13558)
     *   +0x0c (0x134f4): 0xf94006a1  ldr x1, [x21, #0x8]
     *   +0x10 (0x134f8): 0x39400028  ldrb w8, [x1]
     *   +0x14 (0x134fc): 0x360002e8  tbz w8, #0, +0x5c (0x13558)
     *   +0x18 (0x13500): 0xf9400428  ldr x8, [x1, #0x8]
     *   +0x1c (0x13504): 0xf100751f  cmp x8, #29
     *   +0x20 (0x13508): 0x54000281  b.ne +0x50 (0x13558)
     *   +0x24 (0x1350c): 0xf9400828  ldr x8, [x1, #0x10]
     *   +0x28 (0x13510): 0xf9400109  ldr x9, [x8]
     *   +0x2c (0x13514): 0x580000ca  ldr x10, +0x18 (0x1352c)
     *   +0x30 (0x13518): 0xeb0a013f  cmp x9, x10
     *   +0x34 (0x1351c): 0x540001e1  b.ne +0x3c (0x13558)
     *   +0x38 (0x13520): 0x52800033  mov w19, #1
     *   +0x3c (0x13524): 0x1400000d  b +0x34 (0x13558)
     *   +0x40 (0x13528): 0xd503201f  nop
     *   +0x44 (0x1352c): 0x676f6f672e6d6f63 ("com.goog")
     */
    uint32_t patch[] = {
        saved_bl,
        0x2a0003f3, /* mov w19, w0 */
        0x35000340, /* cbnz w0, 0x13558 */
        0xf94006a1, /* ldr x1, [x21, #0x8] */
        0x39400028, /* ldrb w8, [x1] */
        0x360002e8, /* tbz w8, #0, 0x13558 */
        0xf9400428, /* ldr x8, [x1, #0x8] */
        0xf100751f, /* cmp x8, #29 */
        0x54000281, /* b.ne 0x13558 */
        0xf9400828, /* ldr x8, [x1, #0x10] */
        0xf9400109, /* ldr x9, [x8] */
        0x580000ca, /* ldr x10, 0x1352c */
        0xeb0a013f, /* cmp x9, x10 */
        0x540001e1, /* b.ne 0x13558 */
        0x52800033, /* mov w19, #1 */
        0x1400000d, /* b 0x13558 */
        0xd503201f, /* nop */
        0x2e6d6f63, /* "com." */
        0x676f6f67, /* "goog" */
    };

    if (ptrace(PTRACE_ATTACH, pid, NULL, NULL) < 0) {
        fprintf(stderr, "mosey_vintf_patch: PTRACE_ATTACH(%d) failed: %s\n", pid, strerror(errno));
        close(fd);
        return 1;
    }
    int status = 0;
    waitpid(pid, &status, 0);

    if (pwrite(fd, patch, sizeof(patch), (off_t)bl_addr) != (ssize_t)sizeof(patch)) {
        fprintf(stderr, "mosey_vintf_patch: pwrite failed: %s\n", strerror(errno));
        ptrace(PTRACE_DETACH, pid, NULL, NULL);
        close(fd);
        return 1;
    }

    ptrace(PTRACE_DETACH, pid, NULL, NULL);
    close(fd);
    printf("mosey_vintf_patch: patched servicemanager pid=%d (mosey-only) at 0x%lx\n", pid, (unsigned long)bl_addr);
    return 0;
}
