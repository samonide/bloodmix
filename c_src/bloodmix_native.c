#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#ifndef RENAME_EXCHANGE
#define RENAME_EXCHANGE (1U << 1)
#endif
#endif

static const uint8_t bm_asset_o200k[] = {
#embed "../assets/o200k_base.bpe.zst"
};

static const uint8_t bm_asset_cl100k[] = {
#embed "../assets/cl100k_base.bpe.zst"
};

static const uint8_t bm_asset_p50k[] = {
#embed "../assets/p50k_base.bpe.zst"
};

static const uint8_t bm_asset_r50k[] = {
#embed "../assets/r50k_base.bpe.zst"
};

static const uint8_t bm_asset_jschardet[] = {
#embed "../assets/jschardet.bin.zst"
};

static const uint8_t bm_asset_iconv_dbcs[] = {
#embed "../assets/iconv_dbcs.bin.zst"
};

static const uint8_t *bm_asset_ptr(uint32_t id, size_t *out_len) {
    switch (id) {
        case 0: *out_len = sizeof(bm_asset_o200k);      return bm_asset_o200k;
        case 1: *out_len = sizeof(bm_asset_cl100k);     return bm_asset_cl100k;
        case 2: *out_len = sizeof(bm_asset_p50k);       return bm_asset_p50k;
        case 3: *out_len = sizeof(bm_asset_r50k);       return bm_asset_r50k;
        case 4: *out_len = sizeof(bm_asset_jschardet);  return bm_asset_jschardet;
        case 5: *out_len = sizeof(bm_asset_iconv_dbcs); return bm_asset_iconv_dbcs;
        default: *out_len = 0; return NULL;
    }
}

uint64_t bm_asset_len(uint32_t id) {
    size_t len = 0;
    (void)bm_asset_ptr(id, &len);
    return (uint64_t)len;
}

uint64_t bm_asset_copy(uint32_t id, uint8_t *dst, size_t dst_len) {
    size_t len = 0;
    const uint8_t *src = bm_asset_ptr(id, &len);
    if (!src || dst_len < len || (len > 0 && !dst)) {
        return 0;
    }
    if (len > 0) {
        memcpy(dst, src, len);
    }
    return (uint64_t)len;
}

/* Returns 1 iff path is an existing regular file (following symlinks) executable by this user. */
int32_t bm_is_executable_file(const uint8_t *path_bytes, size_t path_len) {
    if (!path_bytes || path_len == 0 || path_len >= 4096) {
        return 0;
    }
    if (memchr(path_bytes, '\0', path_len) != NULL) {
        return 0;
    }
    char buf[4096];
    memcpy(buf, path_bytes, path_len);
    buf[path_len] = '\0';
    struct stat st;
    if (stat(buf, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }
    return (access(buf, X_OK) == 0) ? 1 : 0;
}

static int32_t bm_write_all(int fd, const uint8_t *data, size_t data_len) {
    size_t written = 0;
    while (written < data_len) {
        ssize_t n = write(fd, data + written, data_len - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return errno ? errno : EIO;
        }
        if (n == 0) {
            return EIO;
        }
        written += (size_t)n;
    }
    return 0;
}

/* Follows symlinks (including dangling final symlinks) so writes target the linked file. */
static int32_t bm_resolve_symlinks(char *target, size_t cap) {
    for (int hop = 0; hop < 40; hop++) {
        struct stat lst;
        if (lstat(target, &lst) != 0) {
            return (errno == ENOENT) ? 0 : (errno ? errno : EIO);
        }
        if (!S_ISLNK(lst.st_mode)) {
            return 0;
        }
        char link_buf[4096];
        ssize_t rlen = readlink(target, link_buf, sizeof(link_buf) - 1);
        if (rlen < 0) {
            return errno ? errno : EIO;
        }
        link_buf[rlen] = '\0';
        if (link_buf[0] == '/') {
            if ((size_t)rlen >= cap) {
                return ENAMETOOLONG;
            }
            memcpy(target, link_buf, (size_t)rlen + 1);
        } else {
            char next_buf[4096];
            const char *slash = strrchr(target, '/');
            int n;
            if (slash) {
                size_t dlen = (size_t)(slash - target);
                if (dlen == 0) {
                    n = snprintf(next_buf, sizeof(next_buf), "/%s", link_buf);
                } else {
                    n = snprintf(next_buf, sizeof(next_buf), "%.*s/%s", (int)dlen, target, link_buf);
                }
            } else {
                n = snprintf(next_buf, sizeof(next_buf), "%s", link_buf);
            }
            if (n < 0 || (size_t)n >= cap) {
                return ENAMETOOLONG;
            }
            memcpy(target, next_buf, (size_t)n + 1);
        }
    }
    return ELOOP;
}

static void bm_parent_dir(const char *path, char *dir_out, size_t cap) {
    const char *slash = strrchr(path, '/');
    if (!slash) {
        snprintf(dir_out, cap, ".");
    } else if (slash == path) {
        snprintf(dir_out, cap, "/");
    } else {
        size_t dlen = (size_t)(slash - path);
        if (dlen >= cap) {
            dlen = cap - 1;
        }
        memcpy(dir_out, path, dlen);
        dir_out[dlen] = '\0';
    }
}

static int32_t bm_write_in_place(const char *target, const uint8_t *data, size_t data_len) {
    int fd = open(target, O_WRONLY | O_TRUNC | O_NOFOLLOW);
    if (fd < 0) {
        return errno ? errno : EIO;
    }
    int32_t werr = bm_write_all(fd, data, data_len);
    if (close(fd) != 0 && werr == 0) {
        werr = errno ? errno : EIO;
    }
    return werr;
}

static int32_t bm_swap_existing(const char *tmp_path, const char *target) {
#if defined(__linux__)
#if defined(SYS_renameat2)
    if (syscall(SYS_renameat2, AT_FDCWD, tmp_path, AT_FDCWD, target, RENAME_EXCHANGE) == 0) {
        (void)unlink(tmp_path);
        return 0;
    }
    int ex_err = errno ? errno : EIO;
    if (ex_err != ENOENT && ex_err != ENOSYS && ex_err != EINVAL && ex_err != EOPNOTSUPP
#ifdef ENOTSUP
        && ex_err != ENOTSUP
#endif
    ) {
        unlink(tmp_path);
        return ex_err;
    }
#endif
#elif defined(__APPLE__) && defined(RENAME_SWAP)
    /* macOS atomic swap (untested on Darwin): swap tmp and target, then remove old file at tmp_path. */
    if (renamex_np(tmp_path, target, RENAME_SWAP) == 0) {
        (void)unlink(tmp_path);
        return 0;
    }
    int ex_err = errno ? errno : EIO;
    if (ex_err != ENOENT && ex_err != ENOSYS && ex_err != EINVAL && ex_err != ENOTSUP) {
        unlink(tmp_path);
        return ex_err;
    }
#endif
    if (rename(tmp_path, target) != 0) {
        int rerr = errno ? errno : EIO;
        unlink(tmp_path);
        return rerr;
    }
    return 0;
}

/*
 * Crash-safe output writer:
 * - Validates pointers and rejects embedded NUL bytes in path.
 * - Preserves symlink targets and existing file permissions.
 * - For hardlinked targets (st_nlink > 1) or writable existing files inside a read-only
 *   directory, writes in place (matching Repomix; not protected against a failed write).
 * - Otherwise writes the complete output to a unique sibling temp file (O_EXCL | O_NOFOLLOW)
 *   and swaps it with the target in one atomic step via renameat2(RENAME_EXCHANGE) on Linux
 *   (or renamex_np(RENAME_SWAP) on macOS), falling back to plain rename(2) if unsupported,
 *   then unlinks the swapped-out old file at the temp path. Zero gap where target is missing.
 * Returns 0 on success, or positive errno on failure.
 */
int32_t bm_write_file_safe(
    const uint8_t *path_bytes,
    size_t path_len,
    const uint8_t *data,
    size_t data_len
) {
    if (!path_bytes || path_len == 0 || path_len >= 4096) {
        return EINVAL;
    }
    if (memchr(path_bytes, '\0', path_len) != NULL) {
        return EINVAL;
    }
    if (data_len > 0 && !data) {
        return EINVAL;
    }

    char target[4096];
    memcpy(target, path_bytes, path_len);
    target[path_len] = '\0';

    int32_t sym_err = bm_resolve_symlinks(target, sizeof(target));
    if (sym_err != 0) {
        return sym_err;
    }

    struct stat dst_st;
    int dst_exists = (stat(target, &dst_st) == 0);

    /* Ignore SIGXFSZ during write so RLIMIT_FSIZE returns EFBIG cleanly and unlinks temp. */
    struct sigaction ign_act;
    struct sigaction old_act;
    memset(&ign_act, 0, sizeof(ign_act));
    ign_act.sa_handler = SIG_IGN;
    int sig_saved = (sigaction(SIGXFSZ, &ign_act, &old_act) == 0);

    /* Non-regular destinations (e.g. /dev/null, FIFO) must be written directly. */
    if (dst_exists && !S_ISREG(dst_st.st_mode)) {
        int fd = open(target, O_WRONLY | O_NOFOLLOW);
        if (fd < 0) {
            int err = errno ? errno : EIO;
            if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
            return err;
        }
        int32_t werr = bm_write_all(fd, data, data_len);
        if (close(fd) != 0 && werr == 0) {
            werr = errno ? errno : EIO;
        }
        if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
        return werr;
    }

    /* Hardlinked target: write in place to preserve link count and inode (not crash-atomic). */
    if (dst_exists && dst_st.st_nlink > 1) {
        int32_t werr = bm_write_in_place(target, data, data_len);
        if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
        return werr;
    }

    char dir[4096];
    bm_parent_dir(target, dir, sizeof(dir));

    static uint32_t tmp_seq = 0;
    long pid = (long)getpid();
    char tmp_path[4096];
    int tmp_fd = -1;
    int open_err = EEXIST;
    for (int attempt = 0; attempt < 64; attempt++) {
        uint32_t seq = ++tmp_seq;
        int n = snprintf(tmp_path, sizeof(tmp_path), "%s/.bloodmix.tmp.%ld.%u", dir, pid, seq);
        if (n < 0 || (size_t)n >= sizeof(tmp_path)) {
            if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
            return ENAMETOOLONG;
        }
        tmp_fd = open(tmp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0666);
        if (tmp_fd >= 0) {
            break;
        }
        open_err = errno ? errno : EIO;
        if (open_err != EEXIST) {
            break;
        }
    }
    if (tmp_fd < 0) {
        /* If the parent dir is not writable but the existing target file is, write in place. */
        if (dst_exists && (open_err == EACCES || open_err == EPERM || open_err == EROFS)) {
            int32_t werr = bm_write_in_place(target, data, data_len);
            if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
            return werr;
        }
        if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
        return open_err;
    }

    if (dst_exists) {
        (void)fchmod(tmp_fd, dst_st.st_mode & 07777);
    }

    int32_t werr = bm_write_all(tmp_fd, data, data_len);
    if (close(tmp_fd) != 0 && werr == 0) {
        werr = errno ? errno : EIO;
    }
    if (werr != 0) {
        unlink(tmp_path);
        if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
        return werr;
    }

    int32_t swap_err = 0;
    if (!dst_exists) {
        if (rename(tmp_path, target) != 0) {
            swap_err = errno ? errno : EIO;
            unlink(tmp_path);
        }
    } else {
        swap_err = bm_swap_existing(tmp_path, target);
    }

    if (sig_saved) sigaction(SIGXFSZ, &old_act, NULL);
    return swap_err;
}
