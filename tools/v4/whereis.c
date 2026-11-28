/* whereis: list what owns which addresses on this AmigaOS machine (ROM modules, libraries,
 * devices, resources, DOS handler seglists), to map PC samples that fall outside a program. */
#include <exec/execbase.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <resources/filesysres.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdarg.h>
static char buf[65536]; static int len;
static void out(const char *f, ...) { va_list a; va_start(a, f); if (len < (int)sizeof(buf) - 200) len += vsprintf(buf + len, f, a); va_end(a); }
extern struct ExecBase *SysBase;
extern struct DosLibrary *DOSBase;

static void lib(const char *kind, struct Library *l)
{
	ULONG lo = 0xFFFFFFFF, hi = 0;
	UWORD n = l->lib_NegSize / 6;
	for (UWORD i = 1; i <= n && i < 400; i++) {
		UBYTE *v = (UBYTE *)l - 6 * i;
		if (*(UWORD *)v != 0x4EF9) continue; /* jmp abs.l */
		ULONG t = *(ULONG *)(v + 2);
		if (t < lo) lo = t;
		if (t > hi) hi = t;
	}
	out("%s %08lx-%08lx base %08lx %s\n", kind, lo, hi, (ULONG)l, l->lib_Node.ln_Name ? l->lib_Node.ln_Name : "?");
}

static void list(const char *kind, struct List *lst)
{
	for (struct Node *n = lst->lh_Head; n->ln_Succ; n = n->ln_Succ) lib(kind, (struct Library *)n);
}

int main(void)
{
	Forbid();
	for (ULONG *r = (ULONG *)SysBase->ResModules; r && *r; r++) {
		ULONG v = *r;
		if (v & 0x80000000) { r = (ULONG *)(v & 0x7FFFFFFF) - 1; continue; }
		struct Resident *res = (struct Resident *)v;
		out("ROMTAG %08lx-%08lx pri %d %s\n", (ULONG)res, (ULONG)res->rt_EndSkip, res->rt_Pri, res->rt_Name ? res->rt_Name : "?");
	}
	list("LIB", &SysBase->LibList);
	list("DEV", &SysBase->DeviceList);
	list("RES", &SysBase->ResourceList);
	struct FileSysResource *fsr = OpenResource(FSRNAME);
	if (fsr)
		for (struct FileSysEntry *e = (struct FileSysEntry *)fsr->fsr_FileSysEntries.lh_Head; e->fse_Node.ln_Succ; e = (struct FileSysEntry *)e->fse_Node.ln_Succ)
			for (BPTR s = e->fse_SegList; s; s = *(BPTR *)BADDR(s)) {
				ULONG *seg = BADDR(s);
				out("FS %08lx-%08lx dostype %08lx ver %08lx %s\n", (ULONG)(seg + 1), (ULONG)seg + seg[-1], e->fse_DosType, e->fse_Version, e->fse_Node.ln_Name ? e->fse_Node.ln_Name : "?");
			}
	Permit();
	fwrite(buf, 1, len, stdout);
	struct DosInfo *di = BADDR(((struct RootNode *)DOSBase->dl_Root)->rn_Info);
	for (struct DevInfo *dv = BADDR(di->di_DevInfo); dv; dv = BADDR(dv->dvi_Next)) {
		if (dv->dvi_Type != DLT_DEVICE || !dv->dvi_SegList) continue;
		UBYTE *nm = BADDR(dv->dvi_Name);
		for (BPTR s = dv->dvi_SegList; s; s = *(BPTR *)BADDR(s)) {
			ULONG *seg = BADDR(s);
			printf("HANDLER %08lx-%08lx %.*s\n", (ULONG)(seg + 1), (ULONG)seg + seg[-1], nm[0], nm + 1);
		}
	}
	return 0;
}
