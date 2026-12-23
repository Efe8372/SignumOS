
#include "tkx_abi.h"

static char line_buf[64];



static void put_uint(unsigned long v) {
    char tmp[20];
    int i = 0;

    if (v == 0) {
        sys_putc('0');
        return;
    }
    while (v > 0 && i < 20) {
        tmp[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i > 0) {
        sys_putc(tmp[--i]);
    }
}

void tkx_main(void) {
    sys_write("C ile yazilmis TKX programina hos geldiniz!\n");

    sys_write("Bir kac karakter yazin (Enter'a kadar, en fazla 63): ");
    int n = 0;
    for (;;) {
        char c = sys_getc();
        if (c == '\n' || c == '\r') { sys_putc('\n'); break; }
        if (n < (int)sizeof(line_buf) - 1) {
            line_buf[n++] = c;
            sys_putc(c);
        }
    }
    line_buf[n] = '\0';

    sys_write("Yazdiginiz (bss'ten geri okundu): ");
    sys_write(line_buf);
    sys_putc('\n');


    sys_write("line_buf[");
    put_uint((unsigned long)(n + 1));
    sys_write("] (henuz yazilmamis, 0 olmali) = ");
    put_uint((unsigned long)(unsigned char)line_buf[n + 1]);
    sys_putc('\n');


    tkos_rtc_t t;
    sys_get_rtc(&t);
    sys_write("Saat: ");
    put_uint(t.hour);
    sys_putc(':');
    put_uint(t.min);
    sys_putc(':');
    put_uint(t.sec);
    sys_putc('\n');


    sys_fb_fillrect(50, 50, 20, 20, 11);


    sys_write("Bir tusa basin: ");
    char c = sys_getc();
    sys_putc(c);
    sys_putc('\n');

    sys_kbd_unfocus();
    sys_write("Tesekkurler, cikiliyor.\n");
    sys_exit(0);
}
