/* Test harness for sesman/chansrv/clipboard_file.c (S2C file list path).
 * Build: gcc ... -DCLIP_SRC='"path/to/clipboard_file.c"' test_clip.c */
#include CLIP_SRC

#include <ctype.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

int g_cliprdr_chan_id = 1;
struct clip_s2c g_clip_s2c;
struct clip_c2s g_clip_c2s;
char g_fuse_clipboard_path[256] = "/nonexistent-fuse";

static char g_out[1 << 20];
static int g_out_size;
static int g_failed;

int
send_channel_data(int chan_id, const char *data, int size)
{
    if (size > (int)sizeof(g_out))
    {
        size = sizeof(g_out);
    }
    memcpy(g_out, data, size);
    g_out_size = size;
    return 0;
}

int
xfuse_path_in_xfuse_fs(const char *path)
{
    return strncmp(path, g_fuse_clipboard_path,
                   strlen(g_fuse_clipboard_path)) == 0;
}

/* client->server path, not exercised here */
int xfuse_clear_clip_dir(void) { return 0; }
int xfuse_file_contents_range(int stream_id, const char *data, int data_bytes) { return 0; }
int xfuse_file_contents_size(int stream_id, int file_size) { return 0; }
int xfuse_add_clip_dir_item(const char *filename, int flags, int size, int lindex) { return 0; }
int clipboard_in_unicode(struct stream *s, char *text, int *num_chars) { return 0; }

/* same as clipboard.c */
int
clipboard_out_unicode(struct stream *s, const char *text, int num_chars)
{
    int index;
    twchar *ltext;

    if ((num_chars < 1) || (text == 0) || g_mbstowcs(0, text, num_chars) < 0)
    {
        return 0;
    }
    ltext = (twchar *) g_malloc((num_chars + 1) * sizeof(twchar), 1);
    g_mbstowcs(ltext, text, num_chars);
    for (index = 0; index < num_chars; index++)
    {
        out_uint16_le(s, ltext[index]);
    }
    g_free(ltext);
    return index * 2;
}

/* percent-encode like file managers do for text/uri-list */
static char *
encode_uri(const char *path)
{
    static const char *hex = "0123456789ABCDEF";
    char *out = malloc(strlen(path) * 3 + 8);
    char *o = out;
    const unsigned char *p;

    o += sprintf(o, "file://");
    for (p = (const unsigned char *)path; *p; p++)
    {
        if (isalnum(*p) || strchr("/-_.~", *p))
        {
            *o++ = *p;
        }
        else
        {
            *o++ = '%';
            *o++ = hex[*p >> 4];
            *o++ = hex[*p & 15];
        }
    }
    *o = 0;
    return out;
}

static int
resp_count(void)
{
    return (g_out_size >= 12) ? *(int *)(g_out + 8) : -1;
}

static void
resp_name(int i, char *buf, int bufsize)
{
    const unsigned char *p = (const unsigned char *)g_out + 12 + i * 592 + 72;
    wchar_t w[261];
    int k;

    for (k = 0; k < 260; k++)
    {
        w[k] = p[2 * k] | (p[2 * k + 1] << 8);
        if (w[k] == 0)
        {
            break;
        }
    }
    w[k] = 0;
    wcstombs(buf, w, bufsize);
}

static void
check(const char *label, const char *data, int expect_count,
      const char *expect_name0)
{
    char name[1024] = "";
    int n;

    g_out_size = 0;
    clipboard_send_data_response_for_file(data, strlen(data));
    n = resp_count();
    if (n > 0)
    {
        resp_name(0, name, sizeof(name));
    }
    if (n != expect_count ||
            (expect_name0 != NULL && strcmp(name, expect_name0) != 0))
    {
        printf("FAIL %-34s count=%d (want %d) name0=[%s]\n", label, n,
               expect_count, name);
        g_failed++;
    }
    else
    {
        printf("ok   %-34s count=%d len(uri)=%zu name0=[%s]\n", label, n,
               strlen(data), name);
    }
}

int
main(int argc, char **argv)
{
    /* argv: base dir with test files prepared by run.sh */
    const char *base = argv[1];
    char path[8192];
    char data[16384];
    char *u1;
    char *u2;

    setlocale(LC_CTYPE, "C.UTF-8");

    /* 1. the file that crashed chansrv on 2026-10-08 */
    const char *bug_name =
        "Компания 2025 23.1 Непрерывность деятельности (доп. РД).xlsx";
    snprintf(path, sizeof(path), "%s/2/РД непрерывность и раскрытие/%s",
             base, bug_name);
    u1 = encode_uri(path);
    check("crash case (60 cyr chars)", u1, 1, bug_name);

    /* file contents for that entry must be readable by full path */
    g_out_size = 0;
    clipboard_send_file_data(7, 0, 0, 4096);
    if (g_out_size > 12 && memcmp(g_out + 12, "hello-clipfix", 13) == 0)
    {
        printf("ok   %-34s read %d bytes\n", "file contents of crash case",
               g_out_size - 12);
    }
    else
    {
        printf("FAIL %-34s size=%d\n", "file contents of crash case",
               g_out_size);
        g_failed++;
    }

    /* 2. same, as x-special/gnome-copied-files with a second file, CRLF */
    snprintf(path, sizeof(path), "%s/plain.txt", base);
    u2 = encode_uri(path);
    snprintf(data, sizeof(data), "copy\n%s\r\n%s\n", u1, u2);
    check("gnome-copied-files, 2 files, CRLF", data, 2, bug_name);

    /* 3. deep Cyrillic path: encoded line > 512 bytes */
    snprintf(path, sizeof(path), "%s/deep/%sфайл.txt", base, argv[2]);
    check("deep path (encoded > 512 B)", encode_uri(path), 1, "файл.txt");

    /* 4. longest allowed Cyrillic name (244 bytes decoded) */
    snprintf(path, sizeof(path), "%s/%s", base, argv[3]);
    check("max-length cyr name", encode_uri(path), 1, NULL);

    /* 5. plain ASCII and %20 still work */
    check("plain ascii", u2, 1, "plain.txt");
    snprintf(path, sizeof(path), "%s/with space.txt", base);
    check("%20 in name", encode_uri(path), 1, "with space.txt");

    /* 6. file in / */
    check("file in root dir", "file:///rootfile-clipfix.txt", 1,
          "rootfile-clipfix.txt");

    /* 7. garbage must be skipped, not crash */
    memset(data, 'A', 3000);
    memcpy(data, "file:///tmp/", 12);
    data[3000] = 0;
    check("3000-byte nonexistent name", data, 0, NULL);
    check("truncated escape %", "file:///tmp/bad%", 0, NULL);
    check("truncated escape %4", "file:///tmp/bad%4", 0, NULL);
    check("invalid escape %ZZ", "file:///tmp/%ZZ", 0, NULL);
    check("no slash", "noslash", 0, NULL);
    check("empty file://", "file://", 0, NULL);
    check("directory", "file:///tmp", 0, NULL);
    check("only newlines", "\n\r\n\n", 0, NULL);

    printf(g_failed ? "\n%d FAILED\n" : "\nALL PASSED\n", g_failed);
    return g_failed ? 1 : 0;
}
