#ifndef S760_FORMAT_H
#define S760_FORMAT_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Bounded, freestanding formatter for the S-760 status display.
 * Supported conversions: %u, %d, %c, %% with optional '+' and zero-pad
 * flags and a decimal field width. It intentionally is not a libc printf.
 */

static inline void s760_format_emit(char *dst, size_t capacity,
                                    size_t *written, char value)
{
    if (dst && capacity && *written + 1u < capacity)
        dst[*written] = value;
    ++*written;
}

static inline void s760_format_number(char *dst, size_t capacity,
                                      size_t *written, uint32_t value,
                                      int negative, int force_sign,
                                      unsigned width, int zero_pad)
{
    char reversed[10];
    unsigned digits = 0u;
    unsigned sign_width = (negative || force_sign) ? 1u : 0u;
    unsigned padding;
    char sign = negative ? '-' : '+';

    do {
        reversed[digits++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value && digits < (unsigned)sizeof reversed);

    padding = width > digits + sign_width ? width - digits - sign_width : 0u;
    if (!zero_pad) {
        while (padding--)
            s760_format_emit(dst, capacity, written, ' ');
    }
    if (sign_width)
        s760_format_emit(dst, capacity, written, sign);
    if (zero_pad) {
        while (padding--)
            s760_format_emit(dst, capacity, written, '0');
    }
    while (digits)
        s760_format_emit(dst, capacity, written, reversed[--digits]);
}

static inline int s760_format(char *dst, size_t capacity,
                              const char *format, ...)
{
    va_list args;
    size_t written = 0u;

    if (dst && capacity)
        dst[0] = '\0';

    va_start(args, format);
    while (*format) {
        unsigned width = 0u;
        int force_sign = 0;
        int zero_pad = 0;
        char conversion;

        if (*format != '%') {
            s760_format_emit(dst, capacity, &written, *format++);
            continue;
        }
        ++format;
        if (*format == '%') {
            s760_format_emit(dst, capacity, &written, '%');
            ++format;
            continue;
        }
        if (*format == '+') {
            force_sign = 1;
            ++format;
        }
        if (*format == '0') {
            zero_pad = 1;
            ++format;
        }
        while (*format >= '0' && *format <= '9') {
            unsigned digit = (unsigned)(*format++ - '0');
            width = width < 100u ? width * 10u + digit : 100u;
        }

        conversion = *format ? *format++ : '\0';
        if (conversion == 'u') {
            s760_format_number(dst, capacity, &written,
                              (uint32_t)va_arg(args, unsigned int),
                              0, force_sign, width, zero_pad);
        } else if (conversion == 'd') {
            int32_t signed_value = (int32_t)va_arg(args, int);
            int negative = signed_value < 0;
            uint32_t magnitude = negative
                ? 0u - (uint32_t)signed_value
                : (uint32_t)signed_value;
            s760_format_number(dst, capacity, &written, magnitude,
                              negative, force_sign, width, zero_pad);
        } else if (conversion == 'c') {
            s760_format_emit(dst, capacity, &written,
                             (char)va_arg(args, int));
        } else {
            s760_format_emit(dst, capacity, &written, '%');
            if (conversion)
                s760_format_emit(dst, capacity, &written, conversion);
        }
    }
    va_end(args);

    if (dst && capacity) {
        size_t end = written < capacity ? written : capacity - 1u;
        dst[end] = '\0';
    }
    return (int)written;
}

#endif
