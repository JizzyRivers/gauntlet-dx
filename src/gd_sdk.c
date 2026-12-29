/* what the network library takes from the C library, without its tables of languages */
int __cdecl _strnicmp(const char *a, const char *b, unsigned int n)
{
	int x = 0, y = 0;

	for (; n; n--, a++, b++) {
		x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
		y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (x != y || !x)
			break;
	}
	return n ? x - y : 0;
}

int __cdecl _wcsnicmp(const unsigned short *a, const unsigned short *b, unsigned int n)
{
	int x = 0, y = 0;

	for (; n; n--, a++, b++) {
		x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
		y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (x != y || !x)
			break;
	}
	return n ? x - y : 0;
}
