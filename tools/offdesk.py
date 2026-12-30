"""Runs a program with a visible window on a Windows desktop of its own, which nobody sees: its window opens, fills the
screen, takes keys and shows pictures as always, but not on the player's screen, and takes no focus there. For what a
hidden run cannot show: the launcher, the window's size and full screen (F11).
Usage: python tools/offdesk.py <seconds> <log file> [--key <second>:<name>]... [--click <second>:<x>,<y>]...
           [--wheel <second>:<notches>]... [--look <second>]... -- <program> <arguments>
  --key   posts a key to the program's window at that second (F1 to F12, ESC, RETURN, SPACE, UP, DOWN, LEFT, RIGHT)
  --click clicks at that place of the window (the F2 menu takes the mouse only, while "Keep playing" is on in it)
  --wheel turns the mouse's wheel (down: below 0) where the mouse was last
  --look  prints the program's windows at that second: place, size, shown or not, its child windows
Ends the program after <seconds> if it still runs (exit code 124 then, else the program's own)."""
import ctypes
import ctypes.wintypes as w
import subprocess
import sys
import time

user, kernel = ctypes.WinDLL("user32", use_last_error=True), ctypes.WinDLL("kernel32", use_last_error=True)
NAME = "star_offdesk"
KEYS = {"ESC": (0x1B, 0x01), "RETURN": (0x0D, 0x1C), "SPACE": (0x20, 0x39), "UP": (0x26, 0x148), "DOWN": (0x28, 0x150),
        "LEFT": (0x25, 0x14B), "RIGHT": (0x27, 0x14D), **{"F%d" % n: (0x6F + n, 0x3A + n) for n in range(1, 11)},
        "F11": (0x7A, 0x57), "F12": (0x7B, 0x58)}


class Startup(ctypes.Structure):
    _fields_ = [("cb", w.DWORD), ("reserved", w.LPWSTR), ("desktop", w.LPWSTR), ("title", w.LPWSTR), ("x", w.DWORD),
                ("y", w.DWORD), ("xs", w.DWORD), ("ys", w.DWORD), ("xc", w.DWORD), ("yc", w.DWORD), ("fill", w.DWORD),
                ("flags", w.DWORD), ("show", w.WORD), ("cb2", w.WORD), ("res2", ctypes.c_void_p), ("stdin", w.HANDLE),
                ("stdout", w.HANDLE), ("stderr", w.HANDLE)]


class Process(ctypes.Structure):
    _fields_ = [("process", w.HANDLE), ("thread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]


class Security(ctypes.Structure):
    _fields_ = [("size", w.DWORD), ("descriptor", ctypes.c_void_p), ("inherit", w.BOOL)]


EACH = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user.CreateDesktopW.restype = w.HANDLE
user.CreateDesktopW.argtypes = [w.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p, w.DWORD, w.DWORD, ctypes.c_void_p]
user.SetThreadDesktop.argtypes = [w.HANDLE]
user.EnumDesktopWindows.argtypes = [w.HANDLE, EACH, w.LPARAM]
user.EnumChildWindows.argtypes = [w.HWND, EACH, w.LPARAM]
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
kernel.CreateFileW.restype = w.HANDLE
kernel.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, ctypes.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
kernel.CreateProcessW.argtypes = [w.LPCWSTR, w.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, w.BOOL, w.DWORD,
                                  ctypes.c_void_p, w.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p]
kernel.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
kernel.GetExitCodeProcess.argtypes = [w.HANDLE, ctypes.c_void_p]
kernel.TerminateProcess.argtypes = [w.HANDLE, w.UINT]


def windows(desk, pid):
    found = []

    def each(handle, _):
        owner = w.DWORD()
        user.GetWindowThreadProcessId(w.HWND(handle), ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(64)
        user.GetClassNameW(w.HWND(handle), name, 64)
        if owner.value == pid and user.IsWindowVisible(w.HWND(handle)):
            found.append((handle, name.value))
        return True
    user.EnumDesktopWindows(desk, EACH(each), 0)
    return found


def place(handle):
    box = w.RECT()
    user.GetWindowRect(w.HWND(handle), ctypes.byref(box))
    return "%d,%d %dx%d%s" % (box.left, box.top, box.right - box.left, box.bottom - box.top,
                              "" if user.IsWindowVisible(w.HWND(handle)) else " (not shown)")


def look(desk, pid, at):
    for handle, name in windows(desk, pid):
        children = []

        def child(one, _):
            children.append(place(one))
            return True
        user.EnumChildWindows(handle, EACH(child), 0)
        inside = "; ".join(children) or "nothing"
        print("%5.1f s  %s: %s; inside it: %s" % (at, name, place(handle), inside), flush=True)


def main():
    split = sys.argv.index("--")
    own, command = sys.argv[1:split], sys.argv[split + 1:]
    seconds, log, todo = float(own[0]), own[1], []
    for what, value in zip(own[2::2], own[3::2]):
        if what == "--key":
            at, key = value.split(":")
            todo.append((float(at), key.upper()))
        elif what == "--click":
            at, spot = value.split(":")
            todo.append((float(at), tuple(int(part) for part in spot.split(","))))
        elif what == "--wheel":
            at, notches = value.split(":")
            todo.append((float(at), int(notches)))
        elif what == "--look":
            todo.append((float(value), None))
    desk = user.CreateDesktopW(NAME, None, None, 0, 0x10000000, None)
    if not desk or not user.SetThreadDesktop(desk):
        sys.exit("no desktop of its own: error %d" % ctypes.get_last_error())
    security = Security(ctypes.sizeof(Security), None, True)
    out = kernel.CreateFileW(log, 0x40000000, 3, ctypes.byref(security), 2, 0x80, None)
    startup = Startup(cb=ctypes.sizeof(Startup), desktop=NAME, flags=0x100, stdout=out, stderr=out)
    process = Process()
    line = ctypes.create_unicode_buffer(subprocess.list2cmdline(command))
    if not kernel.CreateProcessW(None, line, None, None, True, 0, None, None, ctypes.byref(startup),
                                 ctypes.byref(process)):
        sys.exit("could not start it: error %d" % ctypes.get_last_error())
    start, code = time.monotonic(), None
    for at, key in sorted(todo, key=lambda one: one[0]) + [(seconds, "END")]:
        wait = max(0.0, start + at - time.monotonic())
        if kernel.WaitForSingleObject(process.process, int(wait * 1000)) == 0:
            break
        if key is None:
            look(desk, process.pid, at)
        elif key == "END":
            kernel.TerminateProcess(process.process, 124)
            kernel.WaitForSingleObject(process.process, 5000)
        elif isinstance(key, int):
            for handle, _ in windows(desk, process.pid)[:1]:
                for _ in range(abs(key)):
                    user.PostMessageW(handle, 0x20A, (120 if key > 0 else 0xFF88) << 16, 0)
                    time.sleep(0.04)
                print("%5.1f s  wheel turned by %d" % (at, key), flush=True)
        elif isinstance(key, tuple):
            spot = key[0] | key[1] << 16
            for handle, _ in windows(desk, process.pid)[:1]:
                for message, buttons in ((0x200, 0), (0x201, 1), (0x202, 0)): # moved, down, up
                    user.PostMessageW(handle, message, buttons, spot)
                    time.sleep(0.06)
                print("%5.1f s  clicked at %d,%d" % ((at,) + key), flush=True)
        else:
            virtual, scan = KEYS[key]
            for handle, _ in windows(desk, process.pid)[:1]:
                user.PostMessageW(handle, 0x100, virtual, 1 | scan << 16)
                time.sleep(0.08)
                user.PostMessageW(handle, 0x101, virtual, 0xC0000001 | scan << 16)
                print("%5.1f s  %s pressed" % (at, key), flush=True)
    number = w.DWORD()
    kernel.GetExitCodeProcess(process.process, ctypes.byref(number))
    print("exit %d" % number.value)
    sys.exit(number.value & 0xFF)


main()
