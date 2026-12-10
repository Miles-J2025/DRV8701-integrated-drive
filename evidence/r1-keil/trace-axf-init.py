"""Print the first unmapped CPU access during the unchanged AXF fixture setup."""
from pathlib import Path
import runpy
import sys

from unicorn import UC_HOOK_MEM_READ_UNMAPPED, Uc
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_LR


def report(cpu, access, address, size, value, user_data):
    print(f"unmapped read: address=0x{address:08X} size={size}"
          f" PC=0x{cpu.reg_read(UC_ARM_REG_PC):08X}"
          f" LR=0x{cpu.reg_read(UC_ARM_REG_LR):08X}", flush=True)
    return False


def traced_uc(*args):
    cpu = Uc(*args)
    cpu.hook_add(UC_HOOK_MEM_READ_UNMAPPED, report)
    return cpu


fixture = runpy.run_path("tests/d/axf.py")["V17Board"]
fixture.__init__.__globals__["Uc"] = traced_uc
fixture(Path(sys.argv[1]), 4)
