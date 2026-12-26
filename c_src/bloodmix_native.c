#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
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
    /* macOS atomic swap: swap tmp and target, then remove old file at tmp_path. */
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

/* WHATWG/V8-compatible lossy UTF-8 encoder: valid UTF-8 passes through unchanged;
 * each maximal ill-formed subpart becomes U+FFFD (0xEF 0xBF 0xBD) and sets *is_lossy = 1. */
static size_t bm_utf8_lossy_encode(
    const uint8_t *src,
    size_t src_len,
    uint8_t *dst,
    size_t dst_cap,
    int *is_lossy
) {
    *is_lossy = 0;
    size_t i = 0;
    while (i < src_len && src[i] < 0x80) {
        i++;
    }
    if (i == src_len) {
        if (src_len <= dst_cap) {
            memcpy(dst, src, src_len);
        }
        return src_len;
    }

    size_t out = 0;
    if (i > 0) {
        if (i <= dst_cap) {
            memcpy(dst, src, i);
        }
        out = i;
    }

    while (i < src_len) {
        uint8_t b = src[i];
        if (b < 0x80) {
            if (out < dst_cap) dst[out] = b;
            out++;
            i++;
        } else if (b >= 0xC2 && b <= 0xDF) {
            if (i + 1 < src_len && (src[i + 1] & 0xC0) == 0x80) {
                if (out + 2 <= dst_cap) {
                    dst[out] = b;
                    dst[out + 1] = src[i + 1];
                }
                out += 2;
                i += 2;
            } else {
                *is_lossy = 1;
                if (out + 3 <= dst_cap) {
                    dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                }
                out += 3;
                i += 1;
            }
        } else if (b >= 0xE0 && b <= 0xEF) {
            uint8_t lo = (b == 0xE0) ? 0xA0 : 0x80;
            uint8_t hi = (b == 0xED) ? 0x9F : 0xBF;
            if (i + 1 < src_len && src[i + 1] >= lo && src[i + 1] <= hi) {
                if (i + 2 < src_len && (src[i + 2] & 0xC0) == 0x80) {
                    if (out + 3 <= dst_cap) {
                        dst[out] = b;
                        dst[out + 1] = src[i + 1];
                        dst[out + 2] = src[i + 2];
                    }
                    out += 3;
                    i += 3;
                } else {
                    *is_lossy = 1;
                    if (out + 3 <= dst_cap) {
                        dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                    }
                    out += 3;
                    i += 2;
                }
            } else {
                *is_lossy = 1;
                if (out + 3 <= dst_cap) {
                    dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                }
                out += 3;
                i += 1;
            }
        } else if (b >= 0xF0 && b <= 0xF4) {
            uint8_t lo = (b == 0xF0) ? 0x90 : 0x80;
            uint8_t hi = (b == 0xF4) ? 0x8F : 0xBF;
            if (i + 1 < src_len && src[i + 1] >= lo && src[i + 1] <= hi) {
                if (i + 2 < src_len && (src[i + 2] & 0xC0) == 0x80) {
                    if (i + 3 < src_len && (src[i + 3] & 0xC0) == 0x80) {
                        if (out + 4 <= dst_cap) {
                            dst[out] = b;
                            dst[out + 1] = src[i + 1];
                            dst[out + 2] = src[i + 2];
                            dst[out + 3] = src[i + 3];
                        }
                        out += 4;
                        i += 4;
                    } else {
                        *is_lossy = 1;
                        if (out + 3 <= dst_cap) {
                            dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                        }
                        out += 3;
                        i += 3;
                    }
                } else {
                    *is_lossy = 1;
                    if (out + 3 <= dst_cap) {
                        dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                    }
                    out += 3;
                    i += 2;
                }
            } else {
                *is_lossy = 1;
                if (out + 3 <= dst_cap) {
                    dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
                }
                out += 3;
                i += 1;
            }
        } else {
            *is_lossy = 1;
            if (out + 3 <= dst_cap) {
                dst[out] = 0xEF; dst[out + 1] = 0xBF; dst[out + 2] = 0xBD;
            }
            out += 3;
            i += 1;
        }
    }
    return out;
}

/*
 * Lists a directory in one pass, encoding any invalid UTF-8 entry names lossily
 * (with U+FFFD) and marking them with lossy=1 so callers never open a mismatched path.
 * Record format in out_buf: [kind: u8, lossy: u8, len_lo: u8, len_hi: u8, utf8_bytes...].
 * kind: 1=File, 2=Dir, 3=Symlink, 4=Other.
 * Returns total bytes needed (>= 0) on success, or -errno (< 0) on opendir failure.
 */
int64_t bm_list_dir(
    const uint8_t *dir_bytes,
    size_t dir_len,
    uint8_t *out_buf,
    size_t out_cap
) {
    if (!dir_bytes || dir_len == 0) {
        return -(int64_t)EINVAL;
    }
    if (dir_len >= 4096) {
        return -(int64_t)ENAMETOOLONG;
    }
    if (memchr(dir_bytes, '\0', dir_len) != NULL) {
        return -(int64_t)EINVAL;
    }
    char dir_path[4096];
    memcpy(dir_path, dir_bytes, dir_len);
    dir_path[dir_len] = '\0';

    DIR *dp = opendir(dir_path);
    if (!dp) {
        return -(int64_t)(errno ? errno : EIO);
    }

    int dfd = dirfd(dp);
    size_t total = 0;
    struct dirent *ent;
    uint8_t enc[4096];

    for (;;) {
        errno = 0;
        ent = readdir(dp);
        if (ent == NULL) {
            if (errno != 0) {
                int err = errno;
                closedir(dp);
                return -(int64_t)err;
            }
            break;
        }
        const char *nm = ent->d_name;
        if (nm[0] == '.' && (nm[1] == '\0' || (nm[1] == '.' && nm[2] == '\0'))) {
            continue;
        }
        uint8_t kind = 4;
#ifdef DT_REG
        switch (ent->d_type) {
            case DT_REG: kind = 1; break;
            case DT_DIR: kind = 2; break;
            case DT_LNK: kind = 3; break;
            case DT_UNKNOWN: {
                struct stat st;
                if (dfd >= 0 && fstatat(dfd, nm, &st, AT_SYMLINK_NOFOLLOW) == 0) {
                    if (S_ISREG(st.st_mode)) kind = 1;
                    else if (S_ISDIR(st.st_mode)) kind = 2;
                    else if (S_ISLNK(st.st_mode)) kind = 3;
                }
                break;
            }
            default: kind = 4; break;
        }
#else
        struct stat st;
        if (dfd >= 0 && fstatat(dfd, nm, &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISREG(st.st_mode)) kind = 1;
            else if (S_ISDIR(st.st_mode)) kind = 2;
            else if (S_ISLNK(st.st_mode)) kind = 3;
        }
#endif
        size_t nm_len = strlen(nm);
        int is_lossy = 0;
        size_t enc_len = bm_utf8_lossy_encode((const uint8_t *)nm, nm_len, enc, sizeof(enc), &is_lossy);
        if (enc_len > 65535 || enc_len > sizeof(enc)) {
            continue;
        }
        size_t rec_len = 4 + enc_len;
        if (out_buf && total + rec_len <= out_cap) {
            out_buf[total] = kind;
            out_buf[total + 1] = (uint8_t)(is_lossy ? 1 : 0);
            out_buf[total + 2] = (uint8_t)(enc_len & 0xFF);
            out_buf[total + 3] = (uint8_t)((enc_len >> 8) & 0xFF);
            memcpy(out_buf + total + 4, enc, enc_len);
        }
        total += rec_len;
    }

    closedir(dp);
    return (int64_t)total;
}
