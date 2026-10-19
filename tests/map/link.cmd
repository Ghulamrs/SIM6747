/* CORE6x's large map (tools/c6x-map.txt): the whole RAM block, less 4 KB at the top so no address wraps */
--rom_model
--stack_size=0x100000
--heap_size=0x70000000
MEMORY { RAM : origin = 0x68000000, length = 0x97FFF000 }
SECTIONS
{
    .text > RAM  .const > RAM  .data > RAM  .bss > RAM  .far > RAM  .fardata > RAM
    .neardata > RAM  .rodata > RAM  .cinit > RAM  .init_array > RAM  .switch > RAM
    .cio > RAM  .stack > RAM  .sysmem > RAM  .vm6747.eh > RAM
    .c6xabi.exidx > RAM  .c6xabi.extab > RAM
}
