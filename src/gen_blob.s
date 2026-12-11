! The packed asset blob (tools/build_assets.py), linked last in ROM so code
! and the small tables stay low (see the save RAM note in md/m68k_crt1.s).
! Aligned so music streams, which the 68000 addresses in 256-byte units,
! stay aligned.
        .section .rodata.zz_asset_blob, "a"
        .balign 256
        .global _asset_blob
_asset_blob:
        .incbin "src/gen/blob.bin"
