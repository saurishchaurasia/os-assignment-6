/*
 * File Management System using Linux System Calls
 * Operating Systems Assignment
 *
 * Compile : gcc -Wall -Wextra -o fms fms.c
 * Run     : ./fms
 *
 * System calls used: open(), read(), write(), close(), unlink(),
 *                    rename(), stat(), chmod()
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#define NAME_LEN 256
#define TEXT_LEN 4096
#define BUF_SIZE 1024

/* ---------- helper functions ---------- */

/* Read one line from stdin into buf, remove the trailing newline.
 * If the line was longer than the buffer, the rest of it is discarded so
 * that it is not mistaken for the next input.
 * Returns 0 on success, -1 on EOF. */
static int read_line(const char *prompt, char *buf, size_t size)
{
    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (fgets(buf, (int)size, stdin) == NULL)
        return -1;

    size_t len = strcspn(buf, "\n");
    if (buf[len] == '\0') {              /* no newline: line was too long (or EOF) */
        int c;
        while ((c = getchar()) != '\n' && c != EOF)
            ;                            /* discard the remainder of the line */
    }
    buf[len] = '\0';
    return 0;
}

/* Read a file name and reject empty names or names containing '/'. */
static int read_filename(const char *prompt, char *name)
{
    if (read_line(prompt, name, NAME_LEN) < 0)
        return -1;
    if (name[0] == '\0') {
        printf("[ERROR] File name cannot be empty.\n");
        return -1;
    }
    if (strchr(name, '/') != NULL) {
        printf("[ERROR] Invalid file name: '/' is not allowed.\n");
        return -1;
    }
    return 0;
}

/* Read multi-line text until a line containing only a dot ('.'). */
static size_t read_text(char *text, size_t size)
{
    char line[BUF_SIZE];
    size_t used = 0;

    printf("Enter text (type a single '.' on a new line to finish):\n");
    while (read_line(NULL, line, sizeof(line)) == 0) {
        if (strcmp(line, ".") == 0)
            break;
        size_t len = strlen(line);
        if (used + len + 1 >= size) {
            printf("[WARNING] Input limit reached; remaining text ignored.\n");
            break;
        }
        memcpy(text + used, line, len);
        used += len;
        text[used++] = '\n';
    }
    text[used] = '\0';
    return used;
}

/* Print the size of a file in bytes using stat(). */
static void show_size(const char *name)
{
    struct stat st;
    if (stat(name, &st) == -1) {
        printf("[ERROR] Cannot get size of '%s': %s\n", name, strerror(errno));
        return;
    }
    printf("[INFO] Size of '%s' = %lld bytes\n", name, (long long)st.st_size);
}

/* Write all 'count' bytes, handling partial writes and interrupted calls.
 * Returns 0 on success, -1 on failure (errno is set). */
static int write_all(int fd, const char *buf, size_t count)
{
    size_t done = 0;
    while (done < count) {
        ssize_t n = write(fd, buf + done, count - done);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0) {                    /* no progress: avoid an infinite loop */
            errno = EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

/* Close a descriptor and report any error. This matters after writing,
 * because delayed write errors (disk full, quota, network file systems)
 * can be reported by close(). Returns 0 / -1. */
static int close_checked(int fd, const char *name)
{
    if (close(fd) == -1) {
        printf("[ERROR] close() failed for '%s': %s\n", name, strerror(errno));
        return -1;
    }
    return 0;
}

/* Convert mode bits to a string such as "rw-r--r--". */
static void mode_to_string(mode_t m, char *s)
{
    s[0] = (m & S_IRUSR) ? 'r' : '-';
    s[1] = (m & S_IWUSR) ? 'w' : '-';
    s[2] = (m & S_IXUSR) ? 'x' : '-';
    s[3] = (m & S_IRGRP) ? 'r' : '-';
    s[4] = (m & S_IWGRP) ? 'w' : '-';
    s[5] = (m & S_IXGRP) ? 'x' : '-';
    s[6] = (m & S_IROTH) ? 'r' : '-';
    s[7] = (m & S_IWOTH) ? 'w' : '-';
    s[8] = (m & S_IXOTH) ? 'x' : '-';
    s[9] = '\0';
}

/* ---------- Part A operations ---------- */

/* 1. Create a new empty file. O_EXCL makes open() fail if it already exists. */
static void create_file(void)
{
    char name[NAME_LEN];

    if (read_filename("Enter file name to create: ", name) < 0)
        return;

    int fd = open(name, O_CREAT | O_EXCL | O_WRONLY, 0644);
    if (fd == -1) {
        printf("[ERROR] Could not create '%s': %s\n", name, strerror(errno));
        return;
    }
    if (close_checked(fd, name) == -1)
        return;
    printf("[SUCCESS] File '%s' created (fd was %d).\n", name, fd);
}

/* 2. Write text to a file (existing content is replaced). */
static void write_file(void)
{
    char name[NAME_LEN], text[TEXT_LEN];

    if (read_filename("Enter file name to write: ", name) < 0)
        return;

    size_t len = read_text(text, sizeof(text));

    int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
        printf("[ERROR] Could not open '%s' for writing: %s\n", name, strerror(errno));
        return;
    }
    if (write_all(fd, text, len) == -1) {
        printf("[ERROR] Write to '%s' failed: %s\n", name, strerror(errno));
        close(fd);                       /* error path: original error already reported */
        return;
    }
    if (close_checked(fd, name) == -1)
        return;
    printf("[SUCCESS] %zu bytes written to '%s'.\n", len, name);
    show_size(name);                     /* Part C.1 */
}

/* 3. Read and display a file. */
static void read_file(void)
{
    char name[NAME_LEN], buf[BUF_SIZE];

    if (read_filename("Enter file name to read: ", name) < 0)
        return;

    int fd = open(name, O_RDONLY);
    if (fd == -1) {
        printf("[ERROR] Could not open '%s' for reading: %s\n", name, strerror(errno));
        return;
    }
    printf("----- Contents of '%s' -----\n", name);
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        if (write_all(STDOUT_FILENO, buf, (size_t)n) == -1) {
            printf("[ERROR] Cannot display data: %s\n", strerror(errno));
            break;
        }
    }
    if (n == -1)
        printf("[ERROR] Read from '%s' failed: %s\n", name, strerror(errno));
    else
        printf("----- End of file -----\n");
    close(fd);                           /* read-only descriptor: no data can be lost */
}

/* 4. Append text to an existing file. */
static void append_file(void)
{
    char name[NAME_LEN], text[TEXT_LEN];

    if (read_filename("Enter file name to append to: ", name) < 0)
        return;

    /* No O_CREAT: appending to a missing file is reported as an error. */
    int fd = open(name, O_WRONLY | O_APPEND);
    if (fd == -1) {
        printf("[ERROR] Could not open '%s' for appending: %s\n", name, strerror(errno));
        return;
    }
    size_t len = read_text(text, sizeof(text));
    if (write_all(fd, text, len) == -1) {
        printf("[ERROR] Append to '%s' failed: %s\n", name, strerror(errno));
        close(fd);                       /* error path: original error already reported */
        return;
    }
    if (close_checked(fd, name) == -1)
        return;
    printf("[SUCCESS] %zu bytes appended to '%s'.\n", len, name);
    show_size(name);                     /* Part C.1 */
}

/* 5. Copy one file into another. */
static void copy_file(void)
{
    char src[NAME_LEN], dst[NAME_LEN], buf[BUF_SIZE];
    struct stat s1, s2;

    if (read_filename("Enter source file name: ", src) < 0)
        return;
    if (read_filename("Enter destination file name: ", dst) < 0)
        return;

    int in = open(src, O_RDONLY);
    if (in == -1) {
        printf("[ERROR] Could not open source '%s': %s\n", src, strerror(errno));
        return;
    }
    if (fstat(in, &s1) == -1) {
        printf("[ERROR] fstat failed: %s\n", strerror(errno));
        close(in);
        return;
    }
    /* Prevent copying a file onto itself (would truncate it). */
    if (stat(dst, &s2) == 0 && s1.st_ino == s2.st_ino && s1.st_dev == s2.st_dev) {
        printf("[ERROR] Source and destination are the same file.\n");
        close(in);
        return;
    }
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, s1.st_mode & 0777);
    if (out == -1) {
        printf("[ERROR] Could not open destination '%s': %s\n", dst, strerror(errno));
        close(in);
        return;
    }

    ssize_t n;
    long long total = 0;
    int failed = 0;

    while ((n = read(in, buf, sizeof(buf))) > 0) {
        if (write_all(out, buf, (size_t)n) == -1) {
            printf("[ERROR] Write to '%s' failed: %s\n", dst, strerror(errno));
            failed = 1;
            break;
        }
        total += n;
    }
    if (n == -1) {
        printf("[ERROR] Read from '%s' failed: %s\n", src, strerror(errno));
        failed = 1;
    }

    close(in);                           /* read-only descriptor: nothing to lose */
    if (close_checked(out, dst) == -1)   /* written descriptor: check for delayed errors */
        failed = 1;

    if (!failed)
        printf("[SUCCESS] Copied %lld bytes from '%s' to '%s'.\n", total, src, dst);
}

/* 6. Rename a file. */
static void rename_file(void)
{
    char oldn[NAME_LEN], newn[NAME_LEN];

    if (read_filename("Enter current file name: ", oldn) < 0)
        return;
    if (read_filename("Enter new file name: ", newn) < 0)
        return;

    if (rename(oldn, newn) == -1)
        printf("[ERROR] Could not rename '%s' to '%s': %s\n", oldn, newn, strerror(errno));
    else
        printf("[SUCCESS] '%s' renamed to '%s'.\n", oldn, newn);
}

/* 7. Delete a file. */
static void delete_file(void)
{
    char name[NAME_LEN], ans[16];

    if (read_filename("Enter file name to delete: ", name) < 0)
        return;

    if (access(name, F_OK) == -1) {
        printf("[ERROR] Could not delete '%s': %s\n", name, strerror(errno));
        return;
    }
    if (read_line("Are you sure? (y/n): ", ans, sizeof(ans)) < 0 ||
        (ans[0] != 'y' && ans[0] != 'Y')) {
        printf("[INFO] Deletion cancelled.\n");
        return;
    }
    if (unlink(name) == -1)
        printf("[ERROR] Could not delete '%s': %s\n", name, strerror(errno));
    else
        printf("[SUCCESS] File '%s' deleted.\n", name);
}

/* ---------- Part C operations ---------- */

/* 8. Display file size (and current permissions) using stat(). */
static void file_info(void)
{
    char name[NAME_LEN], perm[10];
    struct stat st;

    if (read_filename("Enter file name: ", name) < 0)
        return;
    if (stat(name, &st) == -1) {
        printf("[ERROR] Cannot access '%s': %s\n", name, strerror(errno));
        return;
    }
    mode_to_string(st.st_mode, perm);
    printf("[INFO] File        : %s\n", name);
    printf("[INFO] Size        : %lld bytes\n", (long long)st.st_size);
    printf("[INFO] Inode       : %llu\n", (unsigned long long)st.st_ino);
    printf("[INFO] Permissions : %s (octal %03o)\n", perm, st.st_mode & 0777);
}

/* 9. Change permissions using chmod(). */
static void change_permissions(void)
{
    char name[NAME_LEN], oct[32], perm[10];
    struct stat st;

    if (read_filename("Enter file name: ", name) < 0)
        return;
    if (read_line("Enter new permissions in octal (e.g. 644, 600, 755): ", oct, sizeof(oct)) < 0)
        return;

    char *end;
    errno = 0;
    long mode = strtol(oct, &end, 8);
    if (oct[0] == '\0' || *end != '\0' || errno != 0 || mode < 0 || mode > 0777) {
        printf("[ERROR] Invalid permission value '%s' (use octal 000-777).\n", oct);
        return;
    }
    if (chmod(name, (mode_t)mode) == -1) {
        printf("[ERROR] chmod failed for '%s': %s\n", name, strerror(errno));
        return;
    }
    if (stat(name, &st) == 0) {
        mode_to_string(st.st_mode, perm);
        printf("[SUCCESS] Permissions of '%s' changed to %03o (%s).\n",
               name, st.st_mode & 0777, perm);
    }
}

/* ---------- menu ---------- */

static void show_menu(void)
{
    printf("\n========== FILE MANAGEMENT SYSTEM ==========\n");
    printf(" 1. Create File\n");
    printf(" 2. Write to File\n");
    printf(" 3. Read File\n");
    printf(" 4. Append to File\n");
    printf(" 5. Copy File\n");
    printf(" 6. Rename File\n");
    printf(" 7. Delete File\n");
    printf(" 8. Display File Size / Info\n");
    printf(" 9. Change File Permissions\n");
    printf(" 0. Exit\n");
    printf("============================================\n");
}

int main(void)
{
    char line[64];

    for (;;) {
        show_menu();
        if (read_line("Enter your choice: ", line, sizeof(line)) < 0)
            break;                       /* EOF */

        char *end;
        long choice = strtol(line, &end, 10);
        if (line[0] == '\0' || *end != '\0')
            choice = -1;

        switch (choice) {
        case 1: create_file();        break;
        case 2: write_file();         break;
        case 3: read_file();          break;
        case 4: append_file();        break;
        case 5: copy_file();          break;
        case 6: rename_file();        break;
        case 7: delete_file();        break;
        case 8: file_info();          break;
        case 9: change_permissions(); break;
        case 0:
            printf("Exiting File Management System. Goodbye!\n");
            return 0;
        default:
            printf("[ERROR] Invalid choice. Please enter a number from 0 to 9.\n");
        }
    }
    printf("\nExiting File Management System. Goodbye!\n");
    return 0;
}
