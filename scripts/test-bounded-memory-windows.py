"""Run the native file readers under Windows commit and working set limits.

Build bounded_memory in Release mode, create the fixture with its write command,
then run this script with the same database path and size. Requires pywin32.
"""

import argparse
import ctypes
import json
import subprocess
import time
from pathlib import Path

import win32api
import win32con
import win32event
import win32job
import win32process


def run_reader(exe, database, size, mode):
    budget = size * 1_000_000
    job = win32job.CreateJobObject(None, "")
    level = win32job.JobObjectExtendedLimitInformation
    limits = win32job.QueryInformationJobObject(job, level)
    limits["BasicLimitInformation"]["LimitFlags"] = (
        win32job.JOB_OBJECT_LIMIT_PROCESS_MEMORY | win32job.JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    )
    limits["ProcessMemoryLimit"] = budget
    win32job.SetInformationJobObject(job, level, limits)

    # Set both limits before the native runtime or the database can allocate.
    command = subprocess.list2cmdline([exe, mode, database, str(size)])
    started = time.perf_counter()
    process, thread, _, _ = win32process.CreateProcess(
        None, command, None, None, False, win32con.CREATE_SUSPENDED,
        None, None, win32process.STARTUPINFO()
    )
    try:
        win32job.AssignProcessToJobObject(job, process)
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        # Leave room for page rounding. Disable the minimum and enable the hard maximum.
        page_size = 4096
        max_resident = (budget // page_size - 16) * page_size
        if not kernel.SetProcessWorkingSetSizeEx(
            ctypes.c_void_p(int(process)), ctypes.c_size_t(512 * 1024),
            ctypes.c_size_t(max_resident), 0x02 | 0x04
        ):
            raise ctypes.WinError(ctypes.get_last_error())
        win32process.ResumeThread(thread)
        if win32event.WaitForSingleObject(process, 300_000) != win32event.WAIT_OBJECT_0:
            raise TimeoutError(f"{mode} timed out")
        code = win32process.GetExitCodeProcess(process)
        peak_commit = win32job.QueryInformationJobObject(job, level)["PeakProcessMemoryUsed"]
        peak_resident = win32process.GetProcessMemoryInfo(process)["PeakWorkingSetSize"]
        print(json.dumps({
            "mode": mode, "limit_bytes": budget, "peak_commit": peak_commit,
            "peak_working_set": peak_resident, "exit": code,
            "seconds": round(time.perf_counter() - started, 4),
        }), flush=True)
        if code != 0 or not 0 < peak_commit <= budget or not 0 < peak_resident <= budget:
            raise RuntimeError(f"{mode} did not complete within the budget")
    finally:
        if win32event.WaitForSingleObject(process, 0) == win32event.WAIT_TIMEOUT:
            win32process.TerminateProcess(process, 1)
        thread.Close()
        process.Close()
        job.Close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("database", type=Path)
    parser.add_argument("size", type=int, choices=[10, 100])
    parser.add_argument("--repeat", type=int, default=1)
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("--repeat must be positive")
    win32api.SetErrorMode(win32con.SEM_FAILCRITICALERRORS | win32con.SEM_NOGPFAULTERRORBOX)
    for _ in range(args.repeat):
        for mode in ("small-scan", "small-read"):
            run_reader(args.executable.resolve(strict=True), args.database.resolve(strict=True),
                       args.size, mode)


if __name__ == "__main__":
    main()
