/* Feeds UTF-16LE through the patched decode loop from clipboard.c and wcstombs().
 * In the build tree with the patch applied:
 *   awk "/clipfix2: the client sends UTF-16/{f=1} f&&/wtext\\[index\\] = wchr;/{exit} f" sesman/chansrv/clipboard.c > /tmp/loop_body.inc
 *   gcc -include config_ac.h -I. -Icommon -I/tmp test_utf16.c -o /tmp/t && /tmp/t */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <locale.h>
#include <wchar.h>
#include "arch.h"
#include "parse.h"
static int decode(const unsigned short *u, int n, char *out)
{
    struct stream st, *s = &st; char buf[256]; twchar wtext[128], wchr; int i, index = 0;
    for (i = 0; i < n; i++) { buf[2*i] = u[i] & 0xff; buf[2*i+1] = u[i] >> 8; }
    memset(&st, 0, sizeof(st)); st.data = st.p = buf; st.end = buf + 2*n; st.size = 2*n;
    while (s_check_rem(s, 2))
    {
        in_uint16_le(s, wchr);
#include "loop_body.inc"
        wtext[index] = wchr;
        if (wchr == 0) break;
        index++;
    }
    wtext[index] = 0;
    return (int)wcstombs(out, (wchar_t *)wtext, 256);
}
int main(void)
{
    setlocale(LC_CTYPE, "C.UTF-8");
    struct { const char *name; unsigned short u[16]; int n; const char *want; } t[] = {
        {"cyr",   {0x41,0x416,0x2014,0}, 4, "A\xD0\x96\xE2\x80\x94"},
        {"emoji", {0x41,0xD83D,0xDE00,0x42,0}, 5, "A\xF0\x9F\x98\x80" "B"},
        {"lone hi", {0xD83D,0x41,0}, 3, "\xEF\xBF\xBD" "A"},
        {"lone lo", {0xDE00,0}, 2, "\xEF\xBF\xBD"},
        {"hi at end", {0x41,0xD83D}, 2, "A\xEF\xBF\xBD"},
    };
    int bad = 0;
    for (unsigned k = 0; k < sizeof(t)/sizeof(t[0]); k++) {
        char out[256] = {0}; int r = decode(t[k].u, t[k].n, out);
        int ok = r >= 0 && strcmp(out, t[k].want) == 0;
        printf("%-10s rc=%d %s\n", t[k].name, r, ok ? "OK" : "FAIL"); bad |= !ok;
    }
    return bad;
}
