/* TocLib: which toccata.library is in LIBS: and which is in memory, the original 12.0 or that of patch_toclib.py */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

struct ExecBase *SysBase; struct DosLibrary *DOSBase;
__attribute__((used)) static const char ver[] = "$VER: TocLib 1.0 (28.12.2026)";
#define ORIGINAL 0xb0d0b83bul
#define PATCHED  0x10e08369ul

static void file(const char *name)
{
	static UBYTE b[4096];
	const BPTR f = Open((STRPTR)name, MODE_OLDFILE);
	ULONG h = 0; LONG n, i, a[3], size = 0;
	if (!f) { a[0] = (LONG)name; VPrintf((STRPTR)"%s: not there\n", a); return; }
	while ((n = Read(f, b, sizeof b)) > 0) for (size += n, i = 0; i < n; i++) h = h * 31 + b[i];
	Close(f);
	a[0] = (LONG)name; a[1] = size; a[2] = (LONG)(n < 0 ? "cannot be read" : h == ORIGINAL ? "the original 12.0" : h == PATCHED ? "the patched one" : "ANOTHER VERSION");
	VPrintf((STRPTR)"%s: %ld bytes, %s\n", a);
}
static const char *loop(struct Library *l)      /* the loop that sends AHI's samples, in the code around its first function */
{       /* upside down, or the search finds these */
	static const ULONG bytes[2] = { ~0x1c9d1c81ul, ~0x51c8fff8ul }, longs[2] = { ~0xe2482c9dul, ~0x51c8fffcul };
	const UBYTE *const f = *(UBYTE **)((UBYTE *)l - 4); long i;     /* of the JMP at -6 */
	for (i = -15600; i < 15600; i += 2) {
		const ULONG *const at = (const ULONG *)(f + i);
		if (at[0] == ~longs[0] && at[1] == ~longs[1]) return "the patched one, writes longs";
		if (at[0] == ~bytes[0] && at[1] == ~bytes[1]) return "the original, writes bytes";
	}
	return "neither of the two";
}
static void memory(void)
{
	struct Library *l; LONG a[3]; int was;
	Forbid(); l = (struct Library *)FindName(&SysBase->LibList, (STRPTR)"toccata.library"); was = l != 0; a[1] = l ? l->lib_OpenCnt : 0; Permit();
	if (!(l = OpenLibrary((STRPTR)"toccata.library", 0))) { PutStr((STRPTR)"In memory: it does not open.\n"); return; }
	a[0] = (LONG)loop(l); a[2] = (LONG)(was ? "was there already" : "loaded just now");
	{ LONG v[3]; v[0] = a[0]; v[1] = a[2]; v[2] = a[1]; VPrintf((STRPTR)"In memory: %s (%s, in use by %ld)\n", v); }
	CloseLibrary(l);
}
__attribute__((used, section(".text.unlikely"))) int _start(void)
{
	SysBase = *(struct ExecBase *volatile *)4;
	if (!(DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 37))) return 20;
	file("LIBS:toccata.library"); file("LIBS:toccata.library.org"); memory();
	CloseLibrary((struct Library *)DOSBase);
	return 0;
}
