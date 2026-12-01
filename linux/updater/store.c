#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include "sha256.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

static int path_join(char out[NU_PATH], const char *a, const char *b)
{
    int n = snprintf(out, NU_PATH, "%s/%s", a, b);
    return n > 0 && n < NU_PATH ? 0 : -1;
}
static int hash_name(const char *p)
{
    size_t i;
    if (strlen(p) != 64)
        return 0;
    for (i = 0; i < 64; ++i)
        if (!((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'f')))
            return 0;
    return 1;
}
static int directory(const char *p)
{
    struct stat st;
    if (mkdir(p, 0700) != 0 && errno != EEXIST)
        return -1;
    return lstat(p, &st) == 0 && S_ISDIR(st.st_mode) ? 0 : -1;
}
static int sync_dir(const char *path)
{
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int rc;
    if (fd < 0)
        return -1;
    rc = fsync(fd);
    if (close(fd) != 0)
        rc = -1;
    return rc;
}
static int write_all(int fd, const unsigned char *data, size_t n)
{
    ssize_t sent;
    while (n)
    {
        sent = write(fd, data, n);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent <= 0)
            return -1;
        data += sent;
        n -= (size_t)sent;
    }
    return 0;
}
static int file_hash(const char *file, char hex[65])
{
    unsigned char data[4096], digest[32];
    NU_SHA256 sha;
    ssize_t n;
    int fd = open(file, O_RDONLY | O_NOFOLLOW);
    struct stat st;
    if (fd < 0)
        return -1;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode))
    {
        close(fd);
        return -1;
    }
    nu_sha_init(&sha);
    for (;;)
    {
        n = read(fd, data, sizeof(data));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        nu_sha_update(&sha, data, (size_t)n);
    }
    if (close(fd) != 0 || n < 0)
        return -1;
    nu_sha_final(&sha, digest);
    nu_hex(digest, hex);
    return 0;
}
static int version_path(NU_STORE *s, const char *hash, char directory_path[NU_PATH],
                        char app[NU_PATH])
{
    char relative[96];
    if (!hash_name(hash))
        return -1;
    snprintf(relative, sizeof(relative), "versions/%s", hash);
    return path_join(directory_path, s->root, relative) ||
                   path_join(app, directory_path, "m032_rgb_usb")
               ? -1
               : 0;
}
static int check_elf(NU_STORE *s, const char *file)
{
    unsigned char h[20];
    ssize_t n;
    int fd = open(file, O_RDONLY | O_NOFOLLOW);
    if (fd < 0)
        return -1;
    n = read(fd, h, sizeof(h));
    close(fd);
    return n == 20 && !memcmp(h, "\177ELF", 4) && h[4] == s->host_elf[4] &&
                   h[5] == s->host_elf[5] && h[6] == 1 && (h[16] == 2 || h[16] == 3) &&
                   h[17] == 0 && h[18] == s->host_elf[18] && h[19] == s->host_elf[19]
               ? 0
               : -1;
}
static int valid_version(NU_STORE *s, const char *hash)
{
    char dir[NU_PATH], app[NU_PATH], actual[65];
    struct stat st;
    return version_path(s, hash, dir, app) == 0 && lstat(dir, &st) == 0 && S_ISDIR(st.st_mode) &&
                   file_hash(app, actual) == 0 && !strcmp(actual, hash) && check_elf(s, app) == 0
               ? 0
               : -1;
}
int nu_store_state(NU_STORE *s, char current[65], char previous[65])
{
    char path[NU_PATH], line[140], extra;
    FILE *file;
    struct stat st;
    if (path_join(path, s->root, "active") != 0)
        return -1;
    if (lstat(path, &st) != 0)
    {
        if (errno == ENOENT)
        {
            strcpy(current, "-");
            strcpy(previous, "-");
            return 0;
        }
        return -1;
    }
    if (!S_ISREG(st.st_mode))
        return -1;
    file = fopen(path, "r");
    if (!file)
        return -1;
    if (!fgets(line, sizeof(line), file))
    {
        fclose(file);
        return -1;
    }
    if (fgetc(file) != EOF)
    {
        fclose(file);
        return -1;
    }
    fclose(file);
    if (sscanf(line, "%64s %64s %c", current, previous, &extra) != 2)
        return -1;
    return hash_name(current) && (!strcmp(previous, "-") || hash_name(previous)) ? 0 : -1;
}
static int activate(NU_STORE *s, const char *current, const char *previous)
{
    char path[NU_PATH], tmp[NU_PATH], line[140];
    int fd, n, rc;
    if (path_join(path, s->root, "active") || path_join(tmp, s->root, ".active-XXXXXX"))
        return NU_IO_ERROR;
    fd = mkstemp(tmp);
    if (fd < 0)
        return NU_IO_ERROR;
    n = snprintf(line, sizeof(line), "%s %s\n", current, previous);
    rc = write_all(fd, (const unsigned char *)line, (size_t)n);
    if (fsync(fd) != 0)
        rc = -1;
    if (close(fd) != 0)
        rc = -1;
    if (rc == 0 && rename(tmp, path) == 0)
    {
        if (sync_dir(s->root) == 0)
            return NU_OK;
        return NU_IO_ERROR;
    }
    unlink(tmp);
    return NU_IO_ERROR;
}
void nu_store_abort(NU_STORE *s)
{
    char journal[NU_PATH];
    if (s->fd >= 0)
        close(s->fd);
    if (s->temporary[0])
        unlink(s->temporary);
    if (s->journal_owned && path_join(journal, s->root, ".transfer") == 0)
        unlink(journal);
    s->journal_owned = 0;
    s->fd = -1;
    s->temporary[0] = 0;
    s->received = 0;
    s->size = 0;
    s->wanted[0] = 0;
}
int nu_store_recover(NU_STORE *s)
{
    char journal[NU_PATH], name[80], line[240], extra;
    unsigned long long ino, dev;
    unsigned int size, crc;
    struct stat st;
    FILE *file;
    size_t n, i;
    if (path_join(journal, s->root, ".transfer"))
        return -1;
    if (lstat(journal, &st) != 0)
        return errno == ENOENT ? 0 : -1;
    if (!S_ISREG(st.st_mode))
        return -1;
    file = fopen(journal, "r");
    if (!file)
        return -1;
    if (!fgets(line, sizeof(line), file))
    {
        fclose(file);
        return -1;
    }
    if (fscanf(file, "%x %c", &crc, &extra) != 1)
    {
        fclose(file);
        return -1;
    }
    fclose(file);
    n = strlen(line);
    if (nu_crc32((const unsigned char *)line, n, 0) != crc ||
        sscanf(line, "NUSTAGE1 %79s %llu %llu %u %c", name, &ino, &dev, &size, &extra) != 4)
        return -1;
    if (strlen(name) != 16 || strncmp(name, ".incoming-", 10) || size > NU_MAX_FILE)
        return -1;
    for (i = 10; i < 16; ++i)
        if (!((name[i] >= 'a' && name[i] <= 'z') || (name[i] >= 'A' && name[i] <= 'Z') ||
              (name[i] >= '0' && name[i] <= '9')))
            return -1;
    if (path_join(s->temporary, s->root, name))
        return -1;
    if (lstat(s->temporary, &st) == 0)
    {
        if (!S_ISREG(st.st_mode) || (unsigned long long)st.st_ino != ino ||
            (unsigned long long)st.st_dev != dev || st.st_size < 0 || (uint64_t)st.st_size > size)
        {
            s->temporary[0] = 0;
            return -1;
        }
    }
    else if (errno != ENOENT)
    {
        s->temporary[0] = 0;
        return -1;
    }
    s->journal_owned = 1;
    nu_store_abort(s);
    return sync_dir(s->root);
}
int nu_store_init(NU_STORE *s, const char *root)
{
    char path[NU_PATH];
    int fd;
    ssize_t n;
    memset(s, 0, sizeof(*s));
    s->fd = -1;
    if (!root || root[0] != '/' || strlen(root) > NU_PATH - 110 || directory(root) != 0)
        return -1;
    strcpy(s->root, root);
    if (path_join(path, root, "versions") || directory(path) != 0)
        return -1;
    fd = open("/proc/self/exe", O_RDONLY);
    if (fd < 0)
        return -1;
    n = read(fd, s->host_elf, sizeof(s->host_elf));
    close(fd);
    return n == 20 && !memcmp(s->host_elf, "\177ELF", 4) && s->host_elf[5] == 1 ? 0 : -1;
}
int nu_store_begin(NU_STORE *s, uint32_t size, const unsigned char digest[32])
{
    struct statvfs space;
    struct stat st;
    char journal[NU_PATH], record[240];
    int fd, n, rc;
    uint32_t crc;
    if (size < 52 || size > NU_MAX_FILE)
        return NU_BAD_REQUEST;
    nu_store_abort(s);
    if (statvfs(s->root, &space) != 0 ||
        (uint64_t)space.f_bavail * space.f_frsize < (uint64_t)size + 65536)
        return NU_IO_ERROR;
    if (path_join(s->temporary, s->root, ".incoming-XXXXXX"))
        return NU_IO_ERROR;
    s->fd = mkstemp(s->temporary);
    if (s->fd < 0)
    {
        s->temporary[0] = 0;
        return NU_IO_ERROR;
    }
    if (fstat(s->fd, &st) != 0 || path_join(journal, s->root, ".transfer"))
    {
        nu_store_abort(s);
        return NU_IO_ERROR;
    }
    fd = open(journal, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0)
    {
        nu_store_abort(s);
        return NU_IO_ERROR;
    }
    s->journal_owned = 1;
    n = snprintf(record, sizeof(record), "NUSTAGE1 %s %llu %llu %u\n",
                 strrchr(s->temporary, '/') + 1, (unsigned long long)st.st_ino,
                 (unsigned long long)st.st_dev, size);
    crc = nu_crc32((const unsigned char *)record, (size_t)n, 0);
    n += snprintf(record + n, sizeof(record) - (size_t)n, "%08x\n", crc);
    rc = write_all(fd, (const unsigned char *)record, (size_t)n);
    if (fsync(fd) != 0)
        rc = -1;
    if (close(fd) != 0)
        rc = -1;
    if (rc != 0 || sync_dir(s->root) != 0)
    {
        nu_store_abort(s);
        return NU_IO_ERROR;
    }
    s->size = size;
    nu_hex(digest, s->wanted);
    return NU_OK;
}
int nu_store_data(NU_STORE *s, uint32_t offset, const unsigned char *data, size_t length)
{
    if (s->fd < 0 || offset != s->received || !length || length > NU_CHUNK ||
        length > s->size - s->received)
        return NU_STATE_ERROR;
    if (write_all(s->fd, data, length) != 0)
    {
        nu_store_abort(s);
        return NU_IO_ERROR;
    }
    s->received += (uint32_t)length;
    return NU_OK;
}
static void prune(NU_STORE *s, const char *current, const char *previous)
{
    char versions[NU_PATH], dir[NU_PATH], app[NU_PATH];
    DIR *list;
    struct dirent *entry;
    if (path_join(versions, s->root, "versions"))
        return;
    list = opendir(versions);
    if (!list)
        return;
    while ((entry = readdir(list)) != NULL)
    {
        if (!hash_name(entry->d_name) || !strcmp(entry->d_name, current) ||
            !strcmp(entry->d_name, previous))
            continue;
        if (valid_version(s, entry->d_name) == 0 && version_path(s, entry->d_name, dir, app) == 0)
        {
            /* Only the verified application in this updater-owned namespace. */
            DIR *contents = opendir(dir);
            struct dirent *child;
            int only_app = 1;
            if (!contents)
                continue;
            while ((child = readdir(contents)) != NULL)
                if (strcmp(child->d_name, ".") && strcmp(child->d_name, "..") &&
                    strcmp(child->d_name, "m032_rgb_usb"))
                    only_app = 0;
            closedir(contents);
            if (only_app && unlink(app) == 0)
                rmdir(dir);
        }
    }
    closedir(list);
}
int nu_store_commit(NU_STORE *s)
{
    char actual[65], current[65], previous[65], dir[NU_PATH], app[NU_PATH], versions[NU_PATH];
    struct stat st;
    int rc;
    if (s->fd < 0 || s->received != s->size)
        return NU_STATE_ERROR;
    if (fchmod(s->fd, 0755) != 0 || fsync(s->fd) != 0)
        return NU_IO_ERROR;
    if (close(s->fd) != 0)
    {
        s->fd = -1;
        return NU_IO_ERROR;
    }
    s->fd = -1;
    if (file_hash(s->temporary, actual) != 0 || strcmp(actual, s->wanted) ||
        check_elf(s, s->temporary) != 0)
        return NU_VERIFY_ERROR;
    if (nu_store_state(s, current, previous) != 0 || version_path(s, s->wanted, dir, app) != 0)
        return NU_STATE_ERROR;
    if (lstat(dir, &st) == 0)
    {
        if (!S_ISDIR(st.st_mode) || valid_version(s, s->wanted) != 0)
            return NU_VERIFY_ERROR;
        unlink(s->temporary);
    }
    else
    {
        if (errno != ENOENT || directory(dir) != 0 || chmod(s->temporary, 0755) != 0 ||
            rename(s->temporary, app) != 0)
            return NU_IO_ERROR;
        if (path_join(versions, s->root, "versions") || sync_dir(dir) != 0 ||
            sync_dir(versions) != 0)
            return NU_IO_ERROR;
    }
    s->temporary[0] = 0;
    if (!strcmp(current, s->wanted))
        rc = NU_OK;
    else
        rc = activate(s, s->wanted, current);
    if (rc == NU_OK && s->journal_owned)
    {
        char journal[NU_PATH];
        if (path_join(journal, s->root, ".transfer") || unlink(journal) != 0 ||
            sync_dir(s->root) != 0)
            return NU_IO_ERROR;
        s->journal_owned = 0;
    }
    if (rc == NU_OK)
        prune(s, s->wanted, strcmp(current, s->wanted) ? current : previous);
    return rc;
}
int nu_store_rollback(NU_STORE *s)
{
    char current[65], previous[65];
    if (s->fd >= 0 || nu_store_state(s, current, previous) != 0 || !hash_name(previous))
        return NU_STATE_ERROR;
    if (valid_version(s, previous) != 0)
        return NU_VERIFY_ERROR;
    return activate(s, previous, current);
}
int nu_store_seed(NU_STORE *s, const char *file)
{
    unsigned char data[NU_CHUNK], digest[32];
    char current[65], previous[65], hex[65];
    struct stat st;
    int fd, rc;
    ssize_t n;
    unsigned int i, x;
    if (nu_store_state(s, current, previous) != 0)
        return -1;
    if (strcmp(current, "-"))
        return valid_version(s, current);
    if (stat(file, &st) != 0 || st.st_size < 52 || (uint64_t)st.st_size > NU_MAX_FILE ||
        file_hash(file, hex) != 0)
        return -1;
    for (i = 0; i < 32; ++i)
    {
        if (sscanf(hex + i * 2, "%2x", &x) != 1)
            return -1;
        digest[i] = (unsigned char)x;
    }
    rc = nu_store_begin(s, (uint32_t)st.st_size, digest);
    if (rc != NU_OK)
        return -1;
    fd = open(file, O_RDONLY);
    if (fd < 0)
        return -1;
    while ((n = read(fd, data, sizeof(data))) > 0)
    {
        rc = nu_store_data(s, s->received, data, (size_t)n);
        if (rc != NU_OK)
            break;
    }
    close(fd);
    if (n < 0 || rc != NU_OK)
        return -1;
    return nu_store_commit(s) == NU_OK ? 0 : -1;
}
