ENTRY(_start)
PHDRS {
  code PT_LOAD FILEHDR PHDRS FLAGS(5);
  data PT_LOAD FLAGS(6);
}
SECTIONS {
  . = 0x36f00000000 + SIZEOF_HEADERS;
  .text : { *(.text* .ltext*) } :code
  .rodata : { *(.rodata* .lrodata*) } :code
  . = ALIGN(4096);
  .data : { *(.data* .ldata*) } :data
  .bss : { *(.bss* .lbss* COMMON) } :data
}
