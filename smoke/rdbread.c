/* rdbread: list the RDB partitions with their boot flags, read-only. Usage: rdbread [device unit] */
#include <stdio.h>
#include <stdlib.h>
#include <exec/types.h>
#include <exec/io.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>

static ULONG be32(const UBYTE *p) { return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3]; }

int main(int argc, char **argv)
{
	const char *dev = argc > 2 ? argv[1] : "scsi.device";
	ULONG unit = argc > 2 ? strtoul(argv[2], 0, 10) : 0;
	struct MsgPort *port = CreateMsgPort();
	struct IOStdReq *io = (struct IOStdReq *)CreateIORequest(port, sizeof(struct IOStdReq));
	UBYTE *buf = AllocMem(512, MEMF_PUBLIC);
	ULONG blk, part = 0xFFFFFFFF;
	if (!port || !io || !buf || OpenDevice((CONST_STRPTR)dev, unit, (struct IORequest *)io, 0)) { printf("can't open %s %lu\n", dev, (unsigned long)unit); return 20; }
	for (blk = 0; blk < 16 && part == 0xFFFFFFFF; blk++) {
		io->io_Command = CMD_READ; io->io_Data = buf; io->io_Length = 512; io->io_Offset = blk * 512;
		if (DoIO((struct IORequest *)io)) break;
		if (be32(buf) == 0x5244534B) part = be32(buf + 28);   /* RDSK: rdb_PartitionList */
	}
	while (part != 0xFFFFFFFF) {
		io->io_Command = CMD_READ; io->io_Data = buf; io->io_Length = 512; io->io_Offset = part * 512;
		if (DoIO((struct IORequest *)io) || be32(buf) != 0x50415254) { printf("bad PART at %lu\n", (unsigned long)part); break; }
		ULONG flags = be32(buf + 20);
		printf("block %3lu %-6.*s flags %lu%s%s bootpri %ld\n", (unsigned long)part, buf[36], (char *)buf + 37, (unsigned long)flags,
		       flags & 1 ? " BOOT" : "", flags & 2 ? " NOMOUNT" : "", (long)be32(buf + 128 + 60));
		part = be32(buf + 16);
	}
	CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); DeleteMsgPort(port); FreeMem(buf, 512);
	return 0;
}
