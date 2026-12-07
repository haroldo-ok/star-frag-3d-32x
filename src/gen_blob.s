! The packed asset blob (tools/build_assets.py).  Aligned so music streams,
! which the 68000 addresses in 256-byte units, stay aligned.
        .section .rodata
        .balign 256
        .global _asset_blob
_asset_blob:
        .incbin "src/gen/blob.bin"
