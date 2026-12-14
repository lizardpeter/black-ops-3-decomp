// P0053: Demonware's log messages reach the debugger output.
//
// bdLogMessage (1429C3A20) formats a message and hands it to the registered log subscriber (1435A5698); the game
// registers none, so every Demonware log line (auth replies, lobby connection, task errors) is dropped. The enhanced
// build writes them to OutputDebugStringA instead, as "[dw <type>] <channel> <function>:<line> <message>", so the
// local Demonware service's exchanges (docs/demonware.md) can be followed from outside the game, as the console is
// (P0030). Nothing else changes: no subscriber is called, no state is kept.
#include <stdarg.h>

#include "libs/DemonWareGDK/bdCore/bdLogMessage.h"

extern "C" void OutputDebugStringA(const char *lpOutputString);

namespace
{
struct Out
{
	char *p, *end;
	void put(char c)
	{
		if (p < end)
			*p++ = c;
	}
	void str(const char *s)
	{
		if (!s)
			s = "(null)";
		while (*s)
			put(*s++);
	}
};

void Number(Out &o, unsigned long long v, unsigned base, bool upper, bool negative, int width, char pad)
{
	char digits[24];
	int n = 0;
	const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	do
	{
		digits[n++] = set[v % base];
		v /= base;
	} while (v && n < 24);
	int len = n + (negative ? 1 : 0);
	if (negative && pad == '0')
		o.put('-');
	for (; len < width; ++len)
		o.put(pad);
	if (negative && pad != '0')
		o.put('-');
	while (n)
		o.put(digits[--n]);
}

// The printf subset Demonware's messages use: flags 0 and -, a width, the l, ll, I64, z and h sizes, and d i u x X
// c s p %. Anything else is written as it stands.
void Format(Out &o, const char *f, va_list ap)
{
	while (f && *f)
	{
		if (*f != '%')
		{
			o.put(*f++);
			continue;
		}
		++f;
		char pad = ' ';
		bool left = false;
		for (;; ++f)
		{
			if (*f == '0')
				pad = '0';
			else if (*f == '-')
				left = true;
			else if (*f != '+' && *f != ' ' && *f != '#')
				break;
		}
		int width = 0;
		while (*f >= '0' && *f <= '9')
			width = width * 10 + (*f++ - '0');
		if (*f == '.')
			for (++f; *f >= '0' && *f <= '9'; ++f)
			{
			}
		int size = 0;  // 0 int, 1 long long
		if (f[0] == 'I' && f[1] == '6' && f[2] == '4')
			size = 1, f += 3;
		else if (f[0] == 'l' && f[1] == 'l')
			size = 1, f += 2;
		else if (*f == 'z' || *f == 'I')
			size = 1, ++f;
		else if (*f == 'l' || *f == 'h')
			++f;
		(void)left;
		switch (char c = *f++)
		{
		case 'd':
		case 'i':
		{
			long long v = size ? va_arg(ap, long long) : va_arg(ap, int);
			Number(o, v < 0 ? 0ull - (unsigned long long)v : (unsigned long long)v, 10, false, v < 0, width, pad);
			break;
		}
		case 'u':
		case 'x':
		case 'X':
		{
			unsigned long long v = size ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned int);
			Number(o, v, c == 'u' ? 10 : 16, c == 'X', false, width, pad);
			break;
		}
		case 'p':
			Number(o, (unsigned long long)va_arg(ap, void *), 16, true, false, 16, '0');
			break;
		case 'c':
			o.put((char)va_arg(ap, int));
			break;
		case 's':
			o.str(va_arg(ap, const char *));
			break;
		case 'f':
		case 'g':
			(void)va_arg(ap, double);
			o.put('?');
			break;
		case '%':
			o.put('%');
			break;
		default:
			o.put('%');
			if (c)
				o.put(c);
			else
				--f;
		}
	}
}
}  // namespace

void bdLogMessage(const bdLogMessageType type, const char *const baseChannel, const char *const channel,
                  const char *const file, const char *const function, const unsigned int line,
                  const char *const format, ...)
{
	char text[640];
	Out o{text, text + sizeof(text) - 2};
	o.str("[dw ");
	o.str(type == 0 ? "info" : type == 1 ? "warn" : type == 2 ? "error" : "log");
	o.str("] ");
	o.str(channel);
	o.put(' ');
	o.str(function);
	o.put(':');
	Number(o, line, 10, false, false, 0, ' ');
	o.put(' ');
	va_list ap;
	va_start(ap, format);
	Format(o, format, ap);
	va_end(ap);
	*o.p++ = '\n';
	*o.p = 0;
	OutputDebugStringA(text);
}
