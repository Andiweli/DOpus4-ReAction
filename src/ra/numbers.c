/*
 * numbers.c - numbers with a separator between the thousands: "1,234,567", in German "1.234.567".
 *
 * Included behind ra.c, GPL, see ra.h. NUM_CHARS is the text of the catalog with the two characters: first the one
 * between the thousands, then the decimal point. Only for what is shown: ARexx, scripts and files that are read by
 * programs get plain digits.
 */

#include <stdarg.h>

/* NUM in decimal digits at the end of BUF (28 characters); returns their start. */
static char *num_digits(char *buf, unsigned long long num, char sep)
{
    char *p = buf + 27;
    ULONG low;
    int n = 0;

    *p = 0;
    do {
        if (sep && n && n % 3 == 0) *--p = sep;
        n++;
        if (num >> 32) {
            *--p = '0' + (int)(num % 10);
            num /= 10;
        }
        else { /* much faster */
            low = (ULONG)num;
            *--p = '0' + low % 10;
            num = low / 10;
        }
    } while (num);
    return (p);
}

/*
 * lsprintf() with separators in every decimal number. It knows %s, %c, %x, %d, %u (with "l", for 64 bits "ll"), and "-",
 * "0" and a width. The width of a number is that of its digits: the separators get room of their own.
 */
void num_printf(char *to, char *fmt, ...)
{
    va_list args;
    char digits[30], sep = NUM_CHARS[0], *s, *p, fill;
    unsigned long long num;
    long long val;
    int left, width, size, len;

    va_start(args, fmt);
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            *to++ = *fmt;
            continue;
        }
        left = width = size = 0;
        fill = ' ';
        for (fmt++; *fmt == '-' || *fmt == '0'; fmt++) {
            if (*fmt == '-')
                left = 1;
            else
                fill = '0';
        }
        for (; *fmt >= '0' && *fmt <= '9'; fmt++) width = width * 10 + *fmt - '0';
        for (; *fmt == 'l'; fmt++) size++;
        s = digits;
        switch (*fmt) {
            case 's':
                if (!(s = va_arg(args, char *))) s = "";
                break;
            case 'c':
                digits[0] = va_arg(args, int);
                digits[1] = 0;
                break;
            case 'x':
                num = va_arg(args, ULONG);
                s = digits + 27;
                *s = 0;
                do *--s = "0123456789abcdef"[num & 15];
                while (num >>= 4);
                break;
            case 'd':
            case 'u':
                if (size > 1)
                    val = va_arg(args, long long);
                else if (*fmt == 'd')
                    val = va_arg(args, long);
                else
                    val = va_arg(args, ULONG);
                num = (*fmt == 'd' && val < 0) ? -val : val;
                s = num_digits(digits + 1, num, sep);
                if (*fmt == 'd' && val < 0) *--s = '-';
                if (sep && width) width += (width - 1) / 3;
                break;
            case 0:
                fmt--;
                digits[0] = 0;
                break;
            default: /* "%%" */
                digits[0] = *fmt;
                digits[1] = 0;
        }
        for (len = 0, p = s; *p; p++) len++;
        if (!left)
            for (; width > len; width--) *to++ = fill;
        while (*s) *to++ = *s++;
        for (; width > len; width--) *to++ = ' ';
    }
    *to = 0;
    va_end(args);
}

/* TENTHS / 10 with one decimal and the letter UNIT (0 = none): "1,023.5M" */
void num_tenths(char *to, ULONG tenths, int unit)
{
    num_printf(to, "%lu%lc%lu%lc", tenths / 10, (NUM_CHARS[0] && NUM_CHARS[1]) ? NUM_CHARS[1] : '.', tenths % 10, unit);
}

/* The last point in TEXT, a number made by sprintf(), becomes the decimal point of the language. */
void num_point(char *text)
{
    char *p = NULL;

    for (; *text; text++)
        if (*text == '.') p = text;
    if (p && NUM_CHARS[0] && NUM_CHARS[1]) *p = NUM_CHARS[1];
}
