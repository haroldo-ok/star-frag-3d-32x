| SEGA 32X support code for the 68000
| by Chilly Willy
| Third part of rom header

        .text

| Standard Mars startup code at 0x3F0 - this is included as binary as SEGA
| uses this as a security key. US law allows us to include this as-is because
| it's used for security. The interoperability clauses in the law state this
| trumps copyright... and the Supreme Court agrees. :P

        .word   0x287C,0xFFFF,0xFFC0,0x23FC,0x0000,0x0000,0x00A1,0x5128
        .word   0x46FC,0x2700,0x4BF9,0x00A1,0x0000,0x7001,0x0CAD,0x4D41
        .word   0x5253,0x30EC,0x6600,0x03E6,0x082D,0x0007,0x5101,0x67F8
        .word   0x4AAD,0x0008,0x6710,0x4A6D,0x000C,0x670A,0x082D,0x0000
        .word   0x5101,0x6600,0x03B8,0x102D,0x0001,0x0200,0x000F,0x6706
        .word   0x2B78,0x055A,0x4000,0x7200,0x2C41,0x4E66,0x41F9,0x0000
        .word   0x04D4,0x6100,0x0152,0x6100,0x0176,0x47F9,0x0000,0x04E8
        .word   0x43F9,0x00A0,0x0000,0x45F9,0x00C0,0x0011,0x3E3C,0x0100
        .word   0x7000,0x3B47,0x1100,0x3B47,0x1200,0x012D,0x1100,0x66FA
        .word   0x7425,0x12DB,0x51CA,0xFFFC,0x3B40,0x1200,0x3B40,0x1100
        .word   0x3B47,0x1200,0x149B,0x149B,0x149B,0x149B,0x41F9,0x0000
        .word   0x04C0,0x43F9,0x00FF,0x0000,0x22D8,0x22D8,0x22D8,0x22D8
        .word   0x22D8,0x22D8,0x22D8,0x22D8,0x41F9,0x00FF,0x0000,0x4ED0
        .word   0x1B7C,0x0001,0x5101,0x41F9,0x0000,0x06BC,0xD1FC,0x0088
        .word   0x0000,0x4ED0,0x0404,0x303C,0x076C,0x0000,0x0000,0xFF00
        .word   0x8137,0x0002,0x0100,0x0000,0xAF01,0xD91F,0x1127,0x0021
        .word   0x2600,0xF977,0xEDB0,0xDDE1,0xFDE1,0xED47,0xED4F,0xD1E1
        .word   0xF108,0xD9C1,0xD1E1,0xF1F9,0xF3ED,0x5636,0xE9E9,0x9FBF
        .word   0xDFFF,0x4D41,0x5253,0x2049,0x6E69,0x7469,0x616C,0x2026
        .word   0x2053,0x6563,0x7572,0x6974,0x7920,0x5072,0x6F67,0x7261
        .word   0x6D20,0x2020,0x2020,0x2020,0x2020,0x2043,0x6172,0x7472
        .word   0x6964,0x6765,0x2056,0x6572,0x7369,0x6F6E,0x2020,0x2020
        .word   0x436F,0x7079,0x7269,0x6768,0x7420,0x5345,0x4741,0x2045
        .word   0x4E54,0x4552,0x5052,0x4953,0x4553,0x2C4C,0x5444,0x2E20
        .word   0x3139,0x3934,0x2020,0x2020,0x2020,0x2020,0x2020,0x2020
        .word   0x2020,0x2020,0x2020,0x2020,0x2020,0x2020,0x2020,0x2020
        .word   0x2020,0x2020,0x2020,0x524F,0x4D20,0x5665,0x7273,0x696F
        .word   0x6E20,0x312E,0x3000,0x48E7,0xC040,0x43F9,0x00C0,0x0004
        .word   0x3011,0x303C,0x8000,0x323C,0x0100,0x3E3C,0x0012,0x1018
        .word   0x3280,0xD041,0x51CF,0xFFF8,0x4CDF,0x0203,0x4E75,0x48E7
        .word   0x81C0,0x41F9,0x0000,0x063E,0x43F9,0x00C0,0x0004,0x3298
        .word   0x3298,0x3298,0x3298,0x3298,0x3298,0x3298,0x2298,0x3341
        .word   0xFFFC,0x3011,0x0800,0x0001,0x66F8,0x3298,0x3298,0x7000
        .word   0x22BC,0xC000,0x0000,0x7E0F,0x3340,0xFFFC,0x3340,0xFFFC
        .word   0x3340,0xFFFC,0x3340,0xFFFC,0x51CF,0xFFEE,0x22BC,0x4000
        .word   0x0010,0x7E09,0x3340,0xFFFC,0x3340,0xFFFC,0x3340,0xFFFC
        .word   0x3340,0xFFFC,0x51CF,0xFFEE,0x4CDF,0x0381,0x4E75,0x8114
        .word   0x8F01,0x93FF,0x94FF,0x9500,0x9600,0x9780,0x4000,0x0080
        .word   0x8104,0x8F02,0x48E7,0xC140,0x43F9,0x00A1,0x5180,0x08A9
        .word   0x0007,0xFF80,0x66F8,0x3E3C,0x00FF,0x7000,0x7200,0x337C
        .word   0x00FF,0x0004,0x3341,0x0006,0x3340,0x0008,0x4E71,0x0829
        .word   0x0001,0x000B,0x66F8,0x0641,0x0100,0x51CF,0xFFE8,0x4CDF
        .word   0x0283,0x4E75,0x48E7,0x8180,0x41F9,0x00A1,0x5200,0x08A8
        .word   0x0007,0xFF00,0x66F8,0x3E3C,0x001F,0x20C0,0x20C0,0x20C0
        .word   0x20C0,0x51CF,0xFFF6,0x4CDF,0x0181,0x4E75,0x41F9,0x00FF
        .word   0x0000,0x3E3C,0x07FF,0x7000,0x20C0,0x20C0,0x20C0,0x20C0
        .word   0x20C0,0x20C0,0x20C0,0x20C0,0x51CF,0xFFEE,0x3B7C,0x0000
        .word   0x1200,0x7E0A,0x51CF,0xFFFE,0x43F9,0x00A1,0x5100,0x7000
        .word   0x2340,0x0020,0x2340,0x0024,0x1B7C,0x0003,0x5101,0x2E79
        .word   0x0088,0x0000,0x0891,0x0007,0x66FA,0x7000,0x3340,0x0002
        .word   0x3340,0x0004,0x3340,0x0006,0x2340,0x0008,0x2340,0x000C
        .word   0x3340,0x0010,0x3340,0x0030,0x3340,0x0032,0x3340,0x0038
        .word   0x3340,0x0080,0x3340,0x0082,0x08A9,0x0000,0x008B,0x66F8
        .word   0x6100,0xFF12,0x08E9,0x0000,0x008B,0x67F8,0x6100,0xFF06
        .word   0x08A9,0x0000,0x008B,0x6100,0xFF3C,0x303C,0x0040,0x2229
        .word   0x0020,0x0C81,0x5351,0x4552,0x6700,0x0092,0x303C,0x0080
        .word   0x2229,0x0020,0x0C81,0x5344,0x4552,0x6700,0x0080,0x21FC
        .word   0x0088,0x02A2,0x0070,0x303C,0x0002,0x7200,0x122D,0x0001
        .word   0x1429,0x0080,0xE14A,0x8242,0x0801,0x000F,0x660A,0x0801
        .word   0x0006,0x6700,0x0058,0x6008,0x0801,0x0006,0x6600,0x004E
        .word   0x7020,0x41F9,0x0088,0x0000,0x3C28,0x018E,0x4A46,0x6700
        .word   0x0010,0x3429,0x0028,0x0C42,0x0000,0x67F6,0xB446,0x662C
        .word   0x7000,0x2340,0x0028,0x2340,0x002C,0x3E14,0x2C7C,0xFFFF
        .word   0xFFC0,0x4CD6,0x7FF9,0x44FC,0x0000,0x6014,0x43F9,0x00A1
        .word   0x5100,0x3340,0x0006,0x303C,0x8000,0x6004,0x44FC,0x0001

| At this point (0x800), the Work RAM is clear, the VDP initialized, the
| VRAM/VSRAM/CRAM cleared, the Z80 initialized, the 32X initialized,
| both 32X framebuffers cleared, the 32X palette cleared, the SH2s
| checked for a startup error, the adapter TV mode matches the MD TV
| mode, and the ROM checksum checked. If any error is detected, the
| carry is set, otherwise it is cleared. The 68000 main code is now
| entered.

        jmp     __start+0x00880000+0x3F0

| 68000 General exception handler at 0x806

        jmp     __except+0x00880000+0x3F0

| 68000 Level 4 interrupt handler at 0x80C - HBlank IRQ

        jmp     __hblank+0x00880000+0x3F0

| 68000 Level 6 interrupt handler at 0x812 - VBlank IRQ

        jmp     __vblank+0x00880000+0x3F0

__except:
        move.l  d0,-(sp)
        move.l  4(sp),d0            /* jump table return address */
        sub.w   #0x206,d0           /* 0 = BusError, 6 = AddrError, etc */

| handle exception

        move.l  (sp)+,d0
        addq.l  #4,sp               /* pop jump table return address */
        rte

__hblank:
        rte

__vblank:
        move.l  d0,-(sp)
        move.l  0xFF0FFC,d0
        beq.b   1f
        move.l  a0,-(sp)
        movea.l d0,a0
        jmp     (a0)
1:
        move.l  (sp)+,d0
        rte


__start:
        move.b  #0,0xA15107             /* clear RV - allow SH2 to access ROM */
0:
        cmp.l   #0x4D5F4F4B,0xA15120    /* M_OK */
        bne.b   0b                      /* wait for master ok */
1:
        cmp.l   #0x535F4F4B,0xA15124    /* S_OK */
        bne.b   1b                      /* wait for slave ok */

| init joyports
        move.b  #0x40,0xA10009
        move.b  #0x40,0xA1000B
        move.b  #0x40,0xA10003
        move.b  #0x40,0xA10005

| init MD VDP
        lea     0xC00004,a0
        move.w  #0x8004,(a0) /* reg. 0 - Disable HBL INT */
        move.w  #0x8174,(a0) /* reg. 1 - Enable display, VBL INT, DMA + 28 VCell size */
        move.w  #0x8230,(a0) /* reg. 2 - Plane A =$30*$400=$C000 */
        move.w  #0x832C,(a0) /* reg. 3 - Window  =$2C*$400=$B000 */
        move.w  #0x8407,(a0) /* reg. 4 - Plane B =$7*$2000=$E000 */
        move.w  #0x855E,(a0) /* reg. 5 - sprite table begins at $BC00=$5E*$200 */
        move.w  #0x8600,(a0) /* reg. 6 - not used */
        move.w  #0x8700,(a0) /* reg. 7 - Background Color number*/
        move.w  #0x8800,(a0) /* reg. 8 - not used */
        move.w  #0x8900,(a0) /* reg. 9 - not used */
        move.w  #0x8A01,(a0) /* reg 10 - HInterrupt timing */
        move.w  #0x8B00,(a0) /* reg 11 - $0000abcd a=extr.int b=vscr cd=hscr */
        move.w  #0x8C81,(a0) /* reg 12 - hcell mode + shadow/highight + interlaced mode (40 cell, no shadow, no interlace)*/
        move.w  #0x8D2E,(a0) /* reg 13 - HScroll Table = $B800 */
        move.w  #0x8E00,(a0) /* reg 14 - not used */
        move.w  #0x8F02,(a0) /* reg 15 - auto increment data */
        move.w  #0x9011,(a0) /* reg 16 - scrl screen v&h size (64x64) */
        move.w  #0x9100,(a0) /* reg 17 - window hpos */
        move.w  #0x92FF,(a0) /* reg 18 - window vpos */

| Copy 68000 main loop to Work RAM to keep contention for the ROM with
| SH2s to a minimum.
        lea     __m68k_start(pc),a0
        lea     0x00FF1000,a1
        move.w  #__m68k_end-__m68k_start-1,d0
cpyloop:
        move.b  (a0)+,(a1)+
        dbra    d0,cpyloop

        move.l  #0,0xA15128         /* COMM8/10: no buttons */
        move.l  #0,0xA1512C         /* COMM12: vblank count, COMM14: input info */

| jump to main loop in Work RAM
        jmp     0xFF1000.l

| ===========================================================================
| Star Frag 3D 32X - the resident 68000 program (runs from Work RAM).
|
|   VBlank:  read up to four pads (plain ports, a Sega Team Player on port 1
|            or an EA 4-Way Play), publish them, count frames, and play one
|            frame of music on the YM2612 + PSG.
|   Main:    serve SH-2 requests posted in COMM0.
|
| COMM map (68000 view 0xA15120 + n):
|   COMM0   SH-2 -> 68000 request: 0x8000 | (ROM offset >> 8) play music,
|           0x0200 stop, 0x0300 detect multitap, 0x0400 pause, 0x0500 resume,
|           0x41aa / 0x42dd / 0x4300 save RAM address / write / read.
|           Cleared when served; a read is answered with 0xFF00 | byte.
|   COMM2   6-button X/Y/Z, 3 bits per pad (bit 2 X, 1 Y, 0 Z; pad 1 lowest)
|   COMM4   68000 -> slave SH-2: DAC drum trigger, (sequence << 8) | drum
|   COMM6   master <-> slave SH-2 render handshake (not used here)
|   COMM8   pads 1 (high byte) and 2 (low byte)
|   COMM10  pads 3 (high byte) and 4 (low byte)
|   COMM12  VBlank counter
|   COMM14  input info: bits 0-1 adapter (0 none, 1 Team Player, 2 4-Way Play),
|           bits 4-7 pads present on the adapter
| Pad byte: bit 0 Up, 1 Down, 2 Left, 3 Right, 4 B, 5 C, 6 A, 7 Start
| ===========================================================================

        .equ    V_SONGPOS,  0xFF0F00    /* long: ROM offset of the next music byte */
        .equ    V_SONGBASE, 0xFF0F04    /* long: ROM offset of the song */
        .equ    V_BANK,     0xFF0F08    /* word: ROM bank mapped at 0x900000 */
        .equ    V_TAP,      0xFF0F0A    /* word: adapter type */
        .equ    V_PLAYING,  0xFF0F0C    /* word */
        .equ    V_DRUMSEQ,  0xFF0F0E    /* word */
        .equ    V_PRESENT,  0xFF0F10    /* word: pads present on the adapter (bits 4-7) */
        .equ    V_PADS,     0xFF0F14    /* 4 bytes: pads 1..4 (Team Player) */
        .equ    V_SRAMADR,  0xFF0F18    /* word: save RAM address */
        .equ    V_XYZ,      0xFF0F1A    /* word: 6-button X/Y/Z, 3 bits per pad */

__m68k_start:
        move.b  #1,0xA15107         /* set RV */
        move.b  #2,0xA130F1         /* SRAM disabled, write protected */
        move.b  #0,0xA15107         /* clear RV */

        move.w  0xA15100,d0
        or.w    #0x8000,d0
        move.w  d0,0xA15100         /* set FM - allow SH2 access to MARS hw */
        move.l  #0,0xA15120         /* let Master SH2 run */

        moveq   #0,d0
        move.l  d0,V_SONGPOS
        move.l  d0,V_SONGBASE
        move.w  #0xFFFF,V_BANK
        move.w  d0,V_TAP
        move.w  d0,V_PLAYING
        move.w  d0,V_DRUMSEQ
        move.w  d0,V_PRESENT
        move.w  d0,V_XYZ

| Z80: out of reset (the YM2612 shares its reset line), then hold its bus
| for good so the 68000 can reach the YM2612 directly.
        move.w  #0x100,0xA11200
        move.w  #0x100,0xA11100
1:      btst    #0,0xA11100
        bne   1b
        bsr     sound_off

        bsr     detect_tap

        lea     vert_blank(pc),a0
        move.l  a0,0xFF0FFC         /* set vertical blank interrupt handler */
        move.w  #0x2000,sr          /* enable interrupts */

main_loop:
        move.w  0xA15120,d0         /* get COMM0 */
        beq     main_loop
        cmpi.w  #0xFF00,d0          /* a reply waiting for the SH-2 */
        bhs     main_loop
        bra     handle_req

handle_req:
        btst    #15,d0
        bne     req_play            /* 0x8000 | ROM offset >> 8 */
        move.w  d0,d1
        lsr.w   #8,d1
        cmpi.w  #2,d1
        beq     req_stop
        cmpi.w  #3,d1
        beq     req_detect
        cmpi.w  #4,d1
        beq     req_pause
        cmpi.w  #5,d1
        beq     req_resume
        cmpi.w  #0x41,d1
        beq     req_sram_addr
        cmpi.w  #0x42,d1
        beq     req_sram_write
        cmpi.w  #0x43,d1
        beq     req_sram_read
req_done:
        move.w  #0,0xA15120         /* done */
        bra     main_loop

req_play:
        move.w  #0x2700,sr
        moveq   #0,d1
        move.w  d0,d1
        andi.w  #0x3FFF,d1
        lsl.l   #8,d1
        move.l  d1,V_SONGBASE
        move.l  d1,V_SONGPOS
        bsr     sound_off
        move.w  #1,V_PLAYING
        move.w  #0x2000,sr
        bra     req_done

req_stop:
        move.w  #0x2700,sr
        move.w  #0,V_PLAYING
        move.l  #0,V_SONGBASE
        bsr     sound_off
        move.w  #0x2000,sr
        bra     req_done

req_pause:                          /* stop where we are, keep the position */
        move.w  #0x2700,sr
        move.w  #0,V_PLAYING
        bsr     sound_off
        move.w  #0x2000,sr
        bra     req_done

req_resume:
        move.w  #0x2700,sr
        tst.l   V_SONGBASE
        beq     1f
        move.w  #1,V_PLAYING
1:      move.w  #0x2000,sr
        bra     req_done

req_detect:
        move.w  #0x2700,sr
        bsr     detect_tap
        move.w  #0x2000,sr
        bra     req_done

| ---------------------------------------------------------------- save RAM
| Standard Sega mapper SRAM on the odd bytes at cartridge $200000.  The 68000
| reaches it through the 1 MB bank window (bank 2) while $A130F1 maps it in;
| the ROM is exactly 2 MB, so nothing of it is hidden meanwhile.
|   0x41aa set address, 0x42dd write byte (address + 1), 0x43xx read byte
|   (address + 1), answered with COMM0 = 0xFF00 | byte.
req_sram_addr:
        andi.w  #0xFF,d0
        move.w  d0,V_SRAMADR
        bra     req_done

req_sram_write:
        move.w  #0x2700,sr
        bsr     sram_on
        move.w  V_SRAMADR,d1
        add.w   d1,d1
        lea     0x900001,a0
        move.b  d0,0(a0,d1.w)
        bsr     sram_off
        addq.w  #1,V_SRAMADR
        move.w  #0x2000,sr
        bra     req_done

req_sram_read:
        move.w  #0x2700,sr
        bsr     sram_on
        move.w  V_SRAMADR,d1
        add.w   d1,d1
        lea     0x900001,a0
        moveq   #0,d0
        move.b  0(a0,d1.w),d0
        bsr     sram_off
        addq.w  #1,V_SRAMADR
        ori.w   #0xFF00,d0
        move.w  d0,0xA15120         /* reply: the SH-2 clears COMM0 */
        move.w  #0x2000,sr
        bra     main_loop

sram_on:
        move.b  #1,0xA130F1         /* SRAM mapped, writable */
        move.w  #2,0xA15104         /* bank window -> cartridge $200000 */
        move.w  #2,V_BANK
        rts

sram_off:
        move.b  #2,0xA130F1         /* SRAM unmapped, write protected */
        move.w  #0xFFFF,V_BANK      /* the music player reselects its bank */
        rts

| ---------------------------------------------------------------- sound
| silence: key off the six FM channels, DAC off, PSG volumes to off
sound_off:
        movem.l d0-d3,-(sp)
        moveq   #0x2B,d2
        moveq   #0,d3
        bsr     ym_write0
        moveq   #0x28,d2
        moveq   #0,d3
        bsr     ym_write0
        moveq   #1,d3
        bsr     ym_write0
        moveq   #2,d3
        bsr     ym_write0
        moveq   #4,d3
        bsr     ym_write0
        moveq   #5,d3
        bsr     ym_write0
        moveq   #6,d3
        bsr     ym_write0
        move.b  #0x9F,0xC00011
        move.b  #0xBF,0xC00011
        move.b  #0xDF,0xC00011
        move.b  #0xFF,0xC00011
        movem.l (sp)+,d0-d3
        rts

| YM2612 writes: d2 = register, d3 = value (busy waits are bounded)
ym_wait:
        move.w  #255,d1
1:      btst    #7,0xA04000
        beq   2f
        dbra    d1,1b
2:      rts
ym_write0:
        bsr   ym_wait
        move.b  d2,0xA04000
        bsr   ym_wait
        move.b  d3,0xA04001
        rts
ym_write1:
        bsr   ym_wait
        move.b  d2,0xA04002
        bsr   ym_wait
        move.b  d3,0xA04003
        rts

| next music byte -> d0 (d5 = ROM offset, advanced).  ROM is read through the
| 1 MB bank window at 0x900000.
get_byte:
        move.l  d5,d1
        swap    d1
        lsr.w   #4,d1
        andi.w  #3,d1
        cmp.w   V_BANK,d1
        beq   1f
        move.w  d1,0xA15104
        move.w  d1,V_BANK
1:      move.l  d5,d1
        andi.l  #0x0FFFFF,d1
        ori.l   #0x900000,d1
        movea.l d1,a1
        move.b  (a1),d0
        addq.l  #1,d5
        rts

| one frame of music: commands up to the next end-of-frame (0x62)
music_frame:
        tst.w   V_PLAYING
        beq     9f
        movem.l d0-d7/a1,-(sp)
        move.l  V_SONGPOS,d5
        move.w  #2000,d7            /* at most this many commands per frame */
1:      subq.w  #1,d7
        beq   8f
        bsr   get_byte
        cmpi.b  #0x62,d0
        beq   8f
        cmpi.b  #0x52,d0
        beq   2f
        cmpi.b  #0x53,d0
        beq   3f
        cmpi.b  #0x50,d0
        beq   4f
        cmpi.b  #0x95,d0
        beq   5f
        cmpi.b  #0x66,d0
        beq   6f
        move.w  #0,V_PLAYING        /* corrupt stream: stop */
        bra   8f
2:      bsr   get_byte
        move.b  d0,d2
        bsr   get_byte
        move.b  d0,d3
        bsr     ym_write0
        bra   1b
3:      bsr   get_byte
        move.b  d0,d2
        bsr   get_byte
        move.b  d0,d3
        bsr     ym_write1
        bra   1b
4:      bsr   get_byte
        move.b  d0,0xC00011
        bra   1b
5:      bsr   get_byte
        andi.w  #0xFF,d0
        move.w  V_DRUMSEQ,d1
        addq.w  #1,d1
        andi.w  #0x7F,d1
        move.w  d1,V_DRUMSEQ
        lsl.w   #8,d1
        or.w    d0,d1
        move.w  d1,0xA15124         /* COMM4: drum for the slave's mixer */
        bra   1b
6:      moveq   #0,d4               /* loop: 4-byte offset from the song start */
        moveq   #3,d6
7:      bsr   get_byte
        lsl.l   #8,d4
        move.b  d0,d4
        dbra    d6,7b
        cmpi.l  #0xFFFFFFFF,d4      /* no loop point: the song plays once */
        bne     10f
        move.w  #0,V_PLAYING
        bsr     sound_off
        bra     8f
10:     move.l  V_SONGBASE,d5
        add.l   d4,d5
        bra   1b
8:      move.l  d5,V_SONGPOS
        movem.l (sp)+,d0-d7/a1
9:      rts

| ---------------------------------------------------------------- pads
| plain 3-button read of the port at a0 -> d0.b (bit set = pressed)
read3:
        move.b  #0x40,(a0)          /* TH = 1 */
        nop
        nop
        move.b  (a0),d0             /* ? 1 C B R L D U */
        move.b  #0x00,(a0)          /* TH = 0 */
        nop
        nop
        move.b  (a0),d1             /* ? 0 S A 0 0 D U */
        move.b  #0x40,(a0)
        not.b   d0
        andi.b  #0x3F,d0
        not.b   d1
        andi.b  #0x30,d1
        lsl.b   #2,d1
        or.b    d1,d0
        rts

| 3- or 6-button pad at a0 -> d0.b (as read3) and d2.b = X/Y/Z (bit 2 X,
| 1 Y, 0 Z; 0 for a 3-button pad).  The pad counts TH edges: the third TH
| low reads U D L R all low on a 6-button pad, the next TH high gives M X Y Z.
read6:
        bsr     read3               /* TH 1, 0, 1 */
        move.w  d0,-(sp)
        moveq   #0,d2
        move.b  #0x00,(a0)          /* TH = 0 (2nd) */
        nop
        nop
        move.b  #0x40,(a0)          /* TH = 1 */
        nop
        nop
        move.b  #0x00,(a0)          /* TH = 0 (3rd) */
        nop
        nop
        move.b  (a0),d1
        andi.b  #0x0F,d1
        bne     1f                  /* not all low: a 3-button pad */
        move.b  #0x40,(a0)          /* TH = 1: ? 1 0 0 M X Y Z */
        nop
        nop
        move.b  (a0),d2
        not.b   d2
        andi.b  #0x07,d2
        move.b  #0x00,(a0)
        nop
1:      move.b  #0x40,(a0)
        move.w  (sp)+,d0
        rts

| Team Player: toggle TR (d6 holds the next level), wait for TL to follow,
| return the nibble in d0 (d0 = -1 on time out)
tp_nibble:
        eori.b  #0x20,d6
        move.b  d6,(a0)
        move.w  #200,d1
1:      move.b  (a0),d0
        move.b  d0,d2
        lsl.b   #1,d2               /* TL (bit 4) -> bit 5 */
        eor.b   d6,d2
        btst    #5,d2
        beq   2f
        dbra    d1,1b
        moveq   #-1,d0
        rts
2:      andi.w  #0x0F,d0
        rts

| detect the adapter: Team Player on port 1, else EA 4-Way Play
detect_tap:
        movem.l d0-d2/d6/a0,-(sp)
        lea     0xA10003,a0
        move.b  #0x60,6(a0)         /* TH, TR outputs */
        move.b  #0x60,(a0)
        nop
        nop
        nop
        nop
        move.b  (a0),d0
        andi.b  #0x0F,d0
        cmpi.b  #0x03,d0
        bne   1f
        move.b  #0x20,(a0)          /* TH = 0 */
        nop
        nop
        nop
        nop
        move.b  (a0),d0
        andi.b  #0x0F,d0
        cmpi.b  #0x0F,d0
        bne   1f
        move.b  #0x60,(a0)
        move.w  #1,V_TAP
        bra   3f
1:      move.b  #0x40,6(a0)         /* back to a plain pad port */
        move.b  #0x40,(a0)
        /* EA 4-Way Play: port 2 selects, port 1 reads */
        move.b  #0x7F,0xA1000B
        move.b  #0x7C,0xA10005
        nop
        nop
        nop
        nop
        move.b  (a0),d0
        andi.b  #0x03,d0
        bne   2f
        move.w  #2,V_TAP
        move.w  #0xF0,V_PRESENT
        bra   3f
2:      move.b  #0x40,0xA1000B
        move.b  #0x40,0xA10005
        move.w  #0,V_TAP
        move.w  #0,V_PRESENT
3:      movem.l (sp)+,d0-d2/d6/a0
        rts

| all pads -> d4 (pads 1,2) and d5 (pads 3,4); d3 = present bits
read_pads:
        moveq   #0,d4
        moveq   #0,d5
        move.w  V_PRESENT,d3
        move.w  V_TAP,d0
        cmpi.w  #1,d0
        beq     rp_team
        cmpi.w  #2,d0
        beq     rp_4way
        lea     0xA10003,a0
        bsr     read6
        move.b  d0,d4
        lsl.w   #8,d4
        move.w  d2,V_XYZ            /* pad 1: bits 0-2 */
        lea     0xA10005,a0
        bsr     read6
        move.b  d0,d4
        lsl.w   #3,d2
        or.w    d2,V_XYZ            /* pad 2: bits 3-5 */
        rts

rp_4way:
        move.w  #0,V_XYZ
        lea     0xA10003,a0
        move.b  #0x0C,0xA10005
        bsr     read3
        move.b  d0,d4
        lsl.w   #8,d4
        move.b  #0x1C,0xA10005
        bsr     read3
        move.b  d0,d4
        move.b  #0x2C,0xA10005
        bsr     read3
        move.b  d0,d5
        lsl.w   #8,d5
        move.b  #0x3C,0xA10005
        bsr     read3
        move.b  d0,d5
        move.b  #0x7C,0xA10005
        rts

rp_team:
        movem.l d6-d7/a2,-(sp)
        move.l  #0,V_PADS
        move.w  #0,V_PRESENT
        move.w  #0,V_XYZ
        lea     0xA10003,a0
        move.b  #0x60,(a0)          /* TH = 1: start over */
        nop
        nop
        move.b  #0x20,(a0)          /* TH = 0, TR = 1 */
        moveq   #0x20,d6
        nop
        nop
        bsr     tp_nibble           /* 2 header nibbles */
        bsr     tp_nibble
        /* 4 controller ids -> d7 (nibbles, port A in the top nibble) */
        moveq   #0,d7
        moveq   #3,d3
1:      bsr     tp_nibble
        tst.w   d0
        bmi   9f
        lsl.w   #4,d7
        or.b    d0,d7
        dbra    d3,1b
        /* the pads' data follow in port order */
        moveq   #0,d3               /* pad index */
2:      rol.w   #4,d7
        move.w  d7,d0
        andi.w  #0x0F,d0
        cmpi.b  #0x0F,d0
        beq   5f                  /* nothing in this port */
        cmpi.b  #1,d0
        bhi   9f                  /* mouse or unknown: stop here */
        move.w  d0,a2               /* 0: 3-button, 1: 6-button */
        bsr     tp_nibble           /* R L D U */
        tst.w   d0
        bmi   9f
        move.b  d0,d2
        andi.b  #0x0F,d2
        move.b  d2,-(sp)            /* keep it (tp_nibble uses d2) */
        bsr     tp_nibble           /* S A C B */
        move.b  (sp)+,d2
        tst.w   d0
        bmi   9f
        lsl.b   #4,d0
        or.b    d0,d2
        not.b   d2
        lea     V_PADS,a1
        move.b  d2,0(a1,d3.w)
        move.w  V_PRESENT,d0
        bset    d3,d0
        move.w  d0,V_PRESENT
        cmpa.w  #0,a2
        beq     5f
        bsr     tp_nibble           /* M X Y Z (6-button pad) */
        tst.w   d0
        bmi     9f
        not.b   d0
        andi.w  #7,d0
        move.w  d3,d1               /* pad index * 3 */
        add.w   d1,d1
        add.w   d3,d1
        lsl.w   d1,d0
        or.w    d0,V_XYZ
5:      addq.w  #1,d3
        cmpi.w  #4,d3
        blt   2b
9:      move.b  #0x60,(a0)          /* TH = 1 ends the transfer */
        move.w  V_PADS,d4
        move.w  V_PADS+2,d5
        move.w  V_PRESENT,d3
        lsl.w   #4,d3
        movem.l (sp)+,d6-d7/a2
        rts

| ---------------------------------------------------------------- VBlank
vert_blank:
        movem.l d1-d7/a1-a2,-(sp)
        bsr     read_pads
        move.w  d4,0xA15128         /* COMM8 */
        move.w  d5,0xA1512A         /* COMM10 */
        move.w  V_TAP,d0
        or.w    d3,d0
        move.w  d0,0xA1512E         /* COMM14 */
        move.w  V_XYZ,0xA15122      /* COMM2: 6-button X/Y/Z of the four pads */
        addq.w  #1,0xA1512C         /* COMM12: frame counter */
        bsr     music_frame
        movem.l (sp)+,d1-d7/a1-a2
        movea.l (sp)+,a0
        move.l  (sp)+,d0
        rte

__m68k_end:

        .align 4
