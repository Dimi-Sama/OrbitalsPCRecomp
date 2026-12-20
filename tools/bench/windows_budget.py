"""Run a benchmark in a Windows job with a shared commit limit and CPU affinity.

python -B tools/bench/windows_budget.py 4 2048 tools/bench/prepare_compare.py shaders ...
The first two numbers are logical processors and MiB for the whole process tree.
This bounds resource use on the test PC, without emulating a particular device.
"""
import ctypes
import os
import subprocess
import sys


class Basic(ctypes.Structure):
    _fields_ = [('process_time', ctypes.c_longlong), ('job_time', ctypes.c_longlong),
                ('flags', ctypes.c_uint32), ('min_ws', ctypes.c_size_t), ('max_ws', ctypes.c_size_t),
                ('active', ctypes.c_uint32), ('affinity', ctypes.c_size_t),
                ('priority', ctypes.c_uint32), ('scheduling', ctypes.c_uint32)]


class Limits(ctypes.Structure):
    _fields_ = [('basic', Basic), ('io', ctypes.c_uint64 * 6), ('process_limit', ctypes.c_size_t),
                ('job_limit', ctypes.c_size_t), ('process_peak', ctypes.c_size_t), ('job_peak', ctypes.c_size_t)]


def main():
    if os.name != 'nt' or len(sys.argv) < 4:
        raise SystemExit(__doc__)
    cpus, mib = map(int, sys.argv[1:3])
    if not 1 <= cpus <= min(os.cpu_count() or 1, ctypes.sizeof(ctypes.c_size_t) * 8) or mib < 128:
        raise SystemExit('invalid processor count or memory limit')
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateJobObjectW.restype = ctypes.c_void_p
    job = ctypes.c_void_p(kernel.CreateJobObjectW(None, None))
    limits = Limits()
    limits.basic.flags = 0x10 | 0x200  # JOB_OBJECT_LIMIT_AFFINITY | JOB_OBJECT_LIMIT_JOB_MEMORY
    limits.basic.affinity = (1 << cpus) - 1
    limits.job_limit = mib * 2**20
    if not job or not kernel.SetInformationJobObject(job, 9, ctypes.byref(limits), ctypes.sizeof(limits)):
        raise ctypes.WinError(ctypes.get_last_error())
    if not kernel.AssignProcessToJobObject(job, ctypes.c_void_p(-1)):
        raise ctypes.WinError(ctypes.get_last_error())
    code = subprocess.call([sys.executable, '-Bu', *sys.argv[3:]])
    if not kernel.QueryInformationJobObject(job, 9, ctypes.byref(limits), ctypes.sizeof(limits), None):
        raise ctypes.WinError(ctypes.get_last_error())
    print(f'{cpus} logical CPUs, peak job commit {limits.job_peak / 2**20:.1f} MiB of {mib} MiB')
    kernel.CloseHandle(job)
    return code


if __name__ == '__main__':
    sys.exit(main())
