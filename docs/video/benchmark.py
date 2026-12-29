# MCU renderer
# Promotional video benchmark
# (C) 2026 Gissio

import argparse
import subprocess
import sys
from pathlib import Path

from capstone import CS_ARCH_ARM, CS_MODE_MCLASS, CS_MODE_THUMB, Cs
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M3

FOLDER = Path(__file__).resolve().parent
SRC = FOLDER.parents[1] / 'src'
BUILD = FOLDER / 'build'

CASES = ['64 px value, 184×84', '12 px value, 96×32']
CLOCK = 72_000_000
SPI_CLOCK = 36_000_000

FLASH = 0x08000000
RAM = 0x20000000
LINKER_SCRIPT = f'''
ENTRY(start)
SECTIONS
{{
    . = {FLASH:#x};
    .text : {{ *(.text*) *(.rodata*) }}
    .data {RAM:#x} : {{ *(.data*) }}
    .bss : {{ *(.bss*) *(COMMON) }}
    /DISCARD/ : {{ *(.ARM*) *(.comment) }}
}}
'''


def build(prefix):
    script = BUILD / 'benchmark.ld'
    script.write_text(LINKER_SCRIPT)
    elf = BUILD / 'benchmark.elf'
    subprocess.run([f'{prefix}gcc', '-mcpu=cortex-m3', '-mthumb', '-std=c11', '-Os', '-Wall',
                    f'-I{SRC}', f'-I{BUILD}', '-nostartfiles', '-T', str(script), '-o', str(elf),
                    str(FOLDER / 'benchmark.c'), str(SRC / 'mcu-renderer.c'),
                    str(SRC / 'mcu-renderer-st7789.c'), '-lgcc'], check=True)

    return elf


def get_section(prefix, elf, name):
    binary = BUILD / 'benchmark.bin'
    subprocess.run([f'{prefix}objcopy', '-O', 'binary', '-j', name, str(elf), str(binary)],
                   check=True)
    return binary.read_bytes()


def get_cycles(instruction):
    """Returns the cycles of an instruction, and the extra ones if it branches.

    From the Cortex-M3 technical reference manual, without flash wait states. Uses 7
    cycles for divisions (2 to 12) and 2 to refill the pipeline (1 to 3).
    """
    name = instruction.mnemonic.split('.')[0]
    operands = instruction.op_str
    refill = 2 if 'pc' in operands else 0
    if name.startswith(('push', 'pop')):
        return 2 + operands.count(','), refill
    if name.startswith(('ldm', 'stm')):
        return 1 + operands.count(','), refill
    if name.startswith('ldr'):
        return 2, refill
    if name.startswith(('udiv', 'sdiv')):
        return 7, 0
    if name.startswith(('umull', 'umlal')):
        return 4, 0
    if name.startswith(('mla', 'mls')):
        return 2, 0
    if name.startswith(('b', 'cb', 'tb')) and not name.startswith(('bic', 'bf')):
        return 1, 2
    return 1, 0


def run(prefix, elf):
    symbols = {}
    for line in subprocess.check_output([f'{prefix}nm', str(elf)], text=True).splitlines():
        address, _, name = line.split()
        symbols[int(address, 16) & ~1] = name
    addresses = {name: address for address, name in symbols.items()}

    machine = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    machine.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M3)
    machine.mem_map(FLASH, 0x20000)
    machine.mem_map(RAM, 0x5000)
    machine.mem_write(FLASH, get_section(prefix, elf, '.text'))
    data = get_section(prefix, elf, '.data')
    if data:
        machine.mem_write(RAM, data)
    machine.reg_write(UC_ARM_REG_SP, RAM + 0x5000)

    disassembler = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
    costs = {}
    results = []
    count = {}
    state = {'next': 0, 'refill': 0, 'return': None}

    def on_instruction(_machine, address, _size, _data):
        name = symbols.get(address)
        if name == 'finish':
            machine.emu_stop()
            return
        if name == 'start_count':
            count.update(instructions=0, cycles=0, bytes=0)
        elif name == 'stop_count':
            results.append(dict(count))
        elif name in ('on_send', 'on_send16') and count:
            count['bytes'] += 1 if name == 'on_send' else 2

        # Leaves out the send callbacks, as they belong to the application
        if name in ('on_send', 'on_send16'):
            state['return'] = machine.reg_read(UC_ARM_REG_LR) & ~1
        elif address == state['return']:
            state['return'] = None
        if state['return'] or not count:
            return

        if address not in costs:
            code = bytes(machine.mem_read(address, 4))
            instruction = next(disassembler.disasm(code, address))
            costs[address] = (*get_cycles(instruction), instruction.size)
        cycles, refill, size = costs[address]
        count['instructions'] += 1
        count['cycles'] += cycles
        if address != state['next']:
            count['cycles'] += state['refill']
        state['next'] = address + size
        state['refill'] = refill

    machine.hook_add(UC_HOOK_CODE, on_instruction)
    machine.emu_start(addresses['start'] | 1, FLASH + 0x20000)

    return results


def main():
    parser = argparse.ArgumentParser(
        description='Counts the Cortex-M3 instructions needed to redraw a value. '
        'Run generate-video.py first, as it creates the fonts.')
    parser.add_argument('--prefix', default='arm-none-eabi-',
                        help='prefix of the ARM toolchain programs, with their folder if needed')
    args = parser.parse_args()

    if not (BUILD / 'font_numbers64.h').exists():
        sys.exit('error: fonts not found; run generate-video.py first')

    for name, result in zip(CASES, run(args.prefix, build(args.prefix)), strict=True):
        print(f'{name}: {result["instructions"]:,} instructions, '
              f'about {result["cycles"]:,} cycles '
              f'({1000 * result["cycles"] / CLOCK:.1f} ms at {CLOCK // 1_000_000} MHz), '
              f'{result["bytes"]:,} bytes over SPI '
              f'({8000 * result["bytes"] / SPI_CLOCK:.1f} ms at {SPI_CLOCK // 1_000_000} MHz)')


if __name__ == '__main__':
    main()
