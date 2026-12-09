"""Exact Windows .31 -> .33 normal-GUI upgrade on a disposable hosted runner.

No layout-test/offscreen flags, binary patches, process injection, AV changes,
real profiles, transactions or mocked browser handler. An unavailable GUI,
blocked browser download or security warning is a failure, never a PASS.
"""
from __future__ import annotations

import argparse
import ctypes
from ctypes import wintypes
import datetime
import hashlib
import http.client
import http.server
import json
import os
from pathlib import Path, PurePosixPath
import re
import secrets
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile

REPO = "Fussy91Czc/cath-wallet-parity"
NEW_NAME = "CATH-Wallet-1.0.33-Windows-x64.zip"
NEW_SIZE = 119607585
NEW_SHA = "89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40"
OLD_NAME = "CATH-Wallet-1.0.31-Windows-x64.zip"
OLD_SHA = "bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c"
RPC_SHA = "aff701de6878c6197d124e51abb7bba518f0df778242ef77f5516165a5fd1321"


class QAError(Exception):
    """Only fixed, reviewed QA messages may enter the public receipt."""


def require(value, message):
    if not value:
        raise QAError(message)


def sha(path):
    with Path(path).open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def windows_powershell_environment():
    # pwsh -> Python otherwise passes PS7's module path into Windows PowerShell.
    # Let that child rebuild its own default path; do not change the parent env.
    return {k: v for k, v in os.environ.items() if k.upper() != "PSMODULEPATH"}


def ps(code, label="Windows preflight command", timeout=30):
    try:
        process = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", "$ErrorActionPreference='Stop'; " + code],
                                 env=windows_powershell_environment(), capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        raise QAError(label + " timed out") from None
    require(process.returncode == 0, label + " failed")
    return process.stdout.decode("utf-8-sig", errors="replace").strip()


def trust_ps(code, phase, evidence):
    # Only public certificate thumbprints or presence booleans are returned. On error,
    # emit this fixed metadata allowlist, never stderr/message/target/command text.
    script = ("$ErrorActionPreference='Stop'; $qaProviderReady=$false; $qaFileDriveReady=$null; $qaFileExists=$null; try { "
              + "Import-Module Microsoft.PowerShell.Security -ErrorAction Stop; "
              + "$qaCertDrive=Get-PSDrive -Name Cert -ErrorAction Stop; "
              + "if ($qaCertDrive.Provider.Name -ne 'Certificate') { throw 'Unexpected certificate provider' }; "
              + "$qaProviderReady=$true; $qaValue = . { " + code + " }; "
              + "[ordered]@{ok=$true; value=$qaValue; certificate_provider_ready=$qaProviderReady; "
              + "filesystem_drive_ready=$qaFileDriveReady; public_certificate_file_exists=$qaFileExists} | ConvertTo-Json -Compress -Depth 3; exit 0 "
              + "} catch { [ordered]@{ok=$false; exception_type=$_.Exception.GetType().FullName; "
              + "hresult=$_.Exception.HResult; category=[string]$_.CategoryInfo.Category; "
              + "fully_qualified_error_id=[string]$_.FullyQualifiedErrorId; certificate_provider_ready=$qaProviderReady; "
              + "filesystem_drive_ready=$qaFileDriveReady; public_certificate_file_exists=$qaFileExists} | ConvertTo-Json -Compress -Depth 3; exit 1 }")
    try:
        process = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script],
                                 env=windows_powershell_environment(), capture_output=True, timeout=20)
    except subprocess.TimeoutExpired:
        evidence.setdefault("command_results", []).append({"phase": phase, "failure_type": "TimeoutExpired"})
        raise QAError("QA trust " + phase + " timed out") from None
    entry = {"phase": phase, "exit_code": process.returncode}
    try:
        value = json.loads(process.stdout.decode("utf-8-sig"))
    except Exception:
        entry["failure_type"] = "InvalidSanitizedPowerShellResult"
        evidence.setdefault("command_results", []).append(entry)
        raise QAError("QA trust " + phase + " returned no sanitized result") from None
    for field in ("certificate_provider_ready", "filesystem_drive_ready", "public_certificate_file_exists"):
        if isinstance(value.get(field), bool):
            entry[field] = value[field]
    if value.get("ok") is not True or process.returncode != 0:
        for field in ("exception_type", "hresult", "category", "fully_qualified_error_id"):
            item = value.get(field)
            if isinstance(item, int):
                entry[field] = item
            elif isinstance(item, str):
                entry[field] = "".join(c for c in item if c.isprintable())[:512]
        evidence.setdefault("command_results", []).append(entry)
        raise QAError("QA trust " + phase + " failed")
    evidence.setdefault("command_results", []).append(entry)
    return value.get("value")


def defender_state():
    return json.loads(ps("Get-MpComputerStatus | Select-Object AntivirusEnabled,RealTimeProtectionEnabled,AMServiceEnabled | ConvertTo-Json -Compress"))


def folder(csidl):
    buffer = ctypes.create_unicode_buffer(32768)
    require(ctypes.windll.shell32.SHGetFolderPathW(None, csidl, None, 0, buffer) == 0, "Known-folder lookup failed")
    return Path(buffer.value)


def prohibited_environment_name(name):
    dropped_prefixes = ("GITHUB", "GH_", "ACTIONS_", "ACTIONS_RUNTIME", "AWS_", "AZURE_")
    dropped_names = {"SSH_AUTH_SOCK", "SSH_AGENT_PID", "GIT_ASKPASS", "MSI_ENDPOINT", "MSI_SECRET", "IDENTITY_ENDPOINT", "IDENTITY_HEADER"}
    return name.upper().startswith(dropped_prefixes) or name.upper() in dropped_names or any(part in name.upper() for part in ("TOKEN", "SECRET", "CREDENTIAL"))


def clean_environment():
    # Neither the source environment nor the filtered values are logged.
    env = {k: v for k, v in os.environ.items() if not prohibited_environment_name(k)}
    env.update(QT_QPA_PLATFORM="windows", QT_QUICK_BACKEND="software", QML_DISABLE_DISK_CACHE="1")
    return env


def verify_child_environment(pid):
    import psutil
    environment = psutil.Process(pid).environ()
    require(not any(prohibited_environment_name(k) for k in environment), "Wallet inherited a prohibited credential environment variable")
    require(environment.get("QT_QPA_PLATFORM") == "windows", "Wallet inherited an unexpected GUI platform")


class NativeChild:
    """Owned ShellExecute target, with the Popen interface used by cleanup."""
    def __init__(self, pid):
        import psutil
        self.native = psutil.Process(pid)
        self.pid = pid

    def poll(self):
        return None if self.native.is_running() else 0

    def terminate(self):
        self.native.terminate()

    def kill(self):
        self.native.kill()

    def wait(self, timeout=None):
        import psutil
        try:
            return self.native.wait(timeout)
        except psutil.TimeoutExpired:
            raise subprocess.TimeoutExpired("owned wallet", timeout) from None


def write_launch_receipt(path, result):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(result), encoding="ascii")
    temporary.replace(path)


def shell_desktop_indicators(process_id=None, thread_id=None):
    """Read only this child's session/desktop; export no arbitrary object names."""
    result = {}
    try:
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetCurrentProcessId.restype = wintypes.DWORD
        kernel.GetCurrentThreadId.restype = wintypes.DWORD
        kernel.ProcessIdToSessionId.argtypes = [wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]
        kernel.ProcessIdToSessionId.restype = wintypes.BOOL
        session = wintypes.DWORD()
        result["session_query_ok"] = bool(kernel.ProcessIdToSessionId(process_id or kernel.GetCurrentProcessId(), ctypes.byref(session)))
        if result["session_query_ok"]:
            result["process_session_id"] = int(session.value)
        user = ctypes.WinDLL("user32", use_last_error=True)
        user.GetProcessWindowStation.restype = wintypes.HANDLE
        user.GetThreadDesktop.argtypes = [wintypes.DWORD]; user.GetThreadDesktop.restype = wintypes.HANDLE
        user.OpenInputDesktop.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        user.OpenInputDesktop.restype = wintypes.HANDLE
        user.CloseDesktop.argtypes = [wintypes.HANDLE]
        user.GetUserObjectInformationW.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p,
                                                  wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]
        user.GetUserObjectInformationW.restype = wintypes.BOOL
        user.GetShellWindow.restype = wintypes.HWND
        def object_name(handle):
            if not handle:
                return None
            name = ctypes.create_unicode_buffer(256); length = wintypes.DWORD()
            if user.GetUserObjectInformationW(handle, 2, name, ctypes.sizeof(name), ctypes.byref(length)):
                return name.value
            return None
        def label(name):
            return {"default": "Default", "winlogon": "Winlogon"}.get((name or "").casefold(), "other")
        station = object_name(user.GetProcessWindowStation())
        observed_thread = thread_id or kernel.GetCurrentThreadId()
        result["thread_id"] = int(observed_thread)  # Private receipt only; never copied to public diagnostics.
        thread = object_name(user.GetThreadDesktop(observed_thread))
        ctypes.set_last_error(0)
        input_handle = user.OpenInputDesktop(0, False, 0x0001)
        input_error = ctypes.get_last_error()
        try:
            input_name = object_name(input_handle)
        finally:
            if input_handle:
                user.CloseDesktop(input_handle)
        result.update(window_station_winsta0=(station or "").casefold() == "winsta0",
                      thread_desktop_query_ok=thread is not None, input_desktop_query_ok=input_name is not None,
                      thread_desktop=label(thread), input_desktop=label(input_name),
                      thread_is_input_desktop=thread is not None and thread == input_name,
                      shell_window_available=bool(user.GetShellWindow()))
        if not input_handle:
            result["input_desktop_win32_error"] = input_error
    except Exception as error:
        result["desktop_probe_failure_type"] = type(error).__name__
    return result


def shell_child(executable, receipt_file):
    """The filtered helper invokes the normal shell security/startup path."""
    result = {"status": "launcher-starting", "phase": "api-setup", "shell_call_returned": False,
              "child_pid_returned": False}
    info = None; kernel = None; ole = None; com_initialized = False
    try:
        write_launch_receipt(receipt_file, result)
        require(sys.platform == "win32", "Native Windows shell is required")
        require(not any(prohibited_environment_name(k) for k in os.environ), "Shell helper inherited credential environment")
        result.update(shell_desktop_indicators())
        class ExecuteInfo(ctypes.Structure):
            _fields_ = [("cbSize", wintypes.DWORD), ("fMask", wintypes.ULONG), ("hwnd", wintypes.HWND),
                        ("lpVerb", wintypes.LPCWSTR), ("lpFile", wintypes.LPCWSTR), ("lpParameters", wintypes.LPCWSTR),
                        ("lpDirectory", wintypes.LPCWSTR), ("nShow", ctypes.c_int), ("hInstApp", wintypes.HINSTANCE),
                        ("lpIDList", ctypes.c_void_p), ("lpClass", wintypes.LPCWSTR), ("hkeyClass", wintypes.HKEY),
                        ("dwHotKey", wintypes.DWORD), ("hIcon", wintypes.HANDLE), ("hProcess", wintypes.HANDLE)]
        shell = ctypes.WinDLL("shell32", use_last_error=True)
        shell.ShellExecuteExW.argtypes = [ctypes.POINTER(ExecuteInfo)]
        shell.ShellExecuteExW.restype = wintypes.BOOL
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetProcessId.argtypes = [wintypes.HANDLE]; kernel.GetProcessId.restype = wintypes.DWORD
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        info = ExecuteInfo(); info.cbSize = ctypes.sizeof(info)
        info.fMask = 0x00000040 | 0x00000100  # NOCLOSEPROCESS | NOASYNC; no zone/security bypass flags.
        info.lpVerb = "open"; info.lpFile = str(executable); info.lpDirectory = str(executable.parent); info.nShow = 1
        # Shell extensions may require STA. This fresh child follows Microsoft's
        # documented ShellExecuteEx initialization; it changes no security flags.
        ole = ctypes.WinDLL("ole32")
        ole.CoInitializeEx.argtypes = [ctypes.c_void_p, wintypes.DWORD]
        ole.CoInitializeEx.restype = wintypes.LONG
        ole.CoUninitialize.argtypes = []; ole.CoUninitialize.restype = None
        result["phase"] = "com-initialization"
        write_launch_receipt(receipt_file, result)
        hresult = int(ole.CoInitializeEx(None, 0x2 | 0x4))  # APARTMENTTHREADED | DISABLE_OLE1DDE.
        com_initialized = hresult in (0, 1)  # S_OK and S_FALSE both require CoUninitialize.
        result.update(com_init_hresult=hresult, com_initialized=com_initialized)
        require(com_initialized, "Normal shell COM initialization failed")
        result.update(status="shell-execute-pending", phase="shell-execute")
        write_launch_receipt(receipt_file, result)
        ctypes.set_last_error(0)
        accepted = bool(shell.ShellExecuteExW(ctypes.byref(info)))
        last_error = ctypes.get_last_error()
        result.update(shell_call_returned=True, shell_result=accepted, win32_error=last_error,
                      hinst_app=int(info.hInstApp or 0), process_handle_returned=bool(info.hProcess))
        if not accepted or not info.hProcess:
            result["status"] = "shell-execute-failed" if not accepted else "shell-returned-no-process"
            raise QAError("Normal Windows shell did not return a process")
        result["phase"] = "process-id"
        ctypes.set_last_error(0)
        pid = kernel.GetProcessId(info.hProcess)
        if not pid:
            result.update(status="process-id-unavailable", process_id_win32_error=ctypes.get_last_error())
        require(bool(pid), "Normal shell returned no wallet PID")
        result.update(status="child-pid-returned", phase="complete", child_pid_returned=True, pid=pid)
        write_launch_receipt(receipt_file, result)
    except Exception as error:
        if result["status"] not in {"shell-execute-failed", "shell-returned-no-process", "process-id-unavailable"}:
            result["status"] = "launcher-exception"
        result["exception_type"] = type(error).__name__
        if isinstance(getattr(error, "winerror", None), int):
            result["exception_win32_error"] = error.winerror
        write_launch_receipt(receipt_file, result)
        raise
    finally:
        if info is not None and info.hProcess and kernel is not None:
            kernel.CloseHandle(info.hProcess)
        if com_initialized:
            ole.CoUninitialize()
            result["com_uninitialized"] = True
            write_launch_receipt(receipt_file, result)


def launch_window_indicators(launcher_pid, executable):
    """Observe fixed security-UI indicators without input, titles or screenshots."""
    import psutil
    result = {"completed": False, "owned_dialog_visible": False,
              "open_file_security_warning_visible": False, "smartscreen_window_visible": False,
              "target_process_count": 0, "target_visible_window_count": 0, "target_process_query_partial": False}
    try:
        owned = {launcher_pid}
        try:
            owned.update(p.pid for p in psutil.Process(launcher_pid).children(recursive=True))
        except psutil.NoSuchProcess:
            pass
        target = os.path.normcase(str(executable.resolve()))
        target_pids = set()
        for process in psutil.process_iter():
            try:
                candidate = process.exe()
                if candidate and os.path.normcase(str(Path(candidate).resolve())) == target:
                    target_pids.add(process.pid)
            except psutil.Error:
                result["target_process_query_partial"] = True
        result["target_process_count"] = len(target_pids)
        result["target_process_present"] = bool(target_pids)
        user = ctypes.WinDLL("user32", use_last_error=True)
        callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        user.EnumWindows.argtypes = [callback_type, wintypes.LPARAM]; user.EnumWindows.restype = wintypes.BOOL
        user.IsWindowVisible.argtypes = [wintypes.HWND]; user.IsWindowVisible.restype = wintypes.BOOL
        user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
        user.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
        user.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
        def inspect(hwnd, unused):
            try:
                if not user.IsWindowVisible(hwnd):
                    return True
                title = ctypes.create_unicode_buffer(512)
                user.GetWindowTextW(hwnd, title, len(title))
                if title.value in {"Open File - Security Warning", "Otevření souboru – upozornění zabezpečení", "Otevření souboru - upozornění zabezpečení"}:
                    result["open_file_security_warning_visible"] = True
                pid = wintypes.DWORD(); user.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
                if pid.value in target_pids:
                    result["target_visible_window_count"] += 1
                name = psutil.Process(pid.value).name().lower()
                if name == "smartscreen.exe":
                    result["smartscreen_window_visible"] = True
                if pid.value not in owned and name not in {"smartscreen.exe", "explorer.exe"}:
                    return True
                window_class = ctypes.create_unicode_buffer(256)
                user.GetClassNameW(hwnd, window_class, len(window_class))
                if pid.value in owned and window_class.value == "#32770":
                    result["owned_dialog_visible"] = True
            except Exception:
                result["some_windows_unavailable"] = True
            return True
        result["completed"] = bool(user.EnumWindows(callback_type(inspect), 0))
        result["target_window_visible"] = result["target_visible_window_count"] > 0
    except Exception as error:
        result["failure_type"] = type(error).__name__
    return result


def file_security_diagnostics(executable, started_utc):
    """Read exact-file signature metadata and bounded existing security logs."""
    result = {"read_only": True, "logging_enabled_or_changed": False,
              "event_matching": "exact-target-path-or-device-equivalent"}
    target = str(executable.resolve()).replace("'", "''")
    try:
        signature = json.loads(ps("Import-Module Microsoft.PowerShell.Security -ErrorAction Stop; "
                                 + "$qaSignature=Get-AuthenticodeSignature -LiteralPath '" + target + "'; "
                                 + "[ordered]@{status=[string]$qaSignature.Status; signature_type=[string]$qaSignature.SignatureType; "
                                 + "signer_present=($null -ne $qaSignature.SignerCertificate)} | ConvertTo-Json -Compress",
                                 "Exact-file signature diagnostic", timeout=15))
        allowed = {"Valid", "UnknownError", "NotSigned", "HashMismatch", "NotTrusted", "NotSupportedFileFormat", "Incompatible"}
        result["signature"] = {"status": signature.get("status") if signature.get("status") in allowed else "other",
                               "signer_present": signature.get("signer_present") is True}
        if signature.get("signature_type") in {"None", "Authenticode", "Catalog"}:
            result["signature"]["signature_type"] = signature["signature_type"]
    except Exception as error:
        result["signature"] = {"failure_type": type(error).__name__}
    code = r"""
Import-Module Microsoft.PowerShell.Diagnostics -ErrorAction Stop
$qaTarget='__TARGET__'
$qaTargetTail=if ($qaTarget -match '^[A-Za-z]:\\') { $qaTarget.Substring(2) } else { $qaTarget }
$qaStart=[DateTime]::Parse('__START__').ToUniversalTime()
$qaSpecifications=@(
 @{label='applocker-exe-dll';name='Microsoft-Windows-AppLocker/EXE and DLL'},
 @{label='code-integrity';name='Microsoft-Windows-CodeIntegrity/Operational'},
 @{label='defender';name='Microsoft-Windows-Windows Defender/Operational'},
 @{label='smartscreen';name='Microsoft-Windows-SmartScreen/Debug'}
)
$qaResults=@()
foreach ($qaSpecification in $qaSpecifications) {
 $qaItem=[ordered]@{log=$qaSpecification.label;query_status='unavailable';event_ids=@();matched_event_count=0}
 try {
  $qaLog=Get-WinEvent -ListLog $qaSpecification.name -ErrorAction Stop
  $qaItem.enabled=[bool]$qaLog.IsEnabled
  if (-not $qaLog.IsEnabled) { $qaItem.query_status='disabled'; $qaResults+=,$qaItem; continue }
  $qaEvents=@()
  try { $qaEvents=@(Get-WinEvent -FilterHashtable @{LogName=$qaSpecification.name;StartTime=$qaStart} -MaxEvents 200 -ErrorAction Stop) }
  catch { if (-not ([string]$_.FullyQualifiedErrorId).StartsWith('NoMatchingEventsFound')) { throw } }
  $qaMatchedIds=@()
  foreach ($qaEvent in $qaEvents) {
   $qaXml=$qaEvent.ToXml()
   if ($qaXml.IndexOf($qaTarget,[StringComparison]::OrdinalIgnoreCase) -ge 0 -or $qaXml.IndexOf($qaTargetTail,[StringComparison]::OrdinalIgnoreCase) -ge 0) {
    $qaMatchedIds+=,[int]$qaEvent.Id
   }
  }
  $qaItem.query_status='complete'
  $qaItem.event_ids=@($qaMatchedIds | Sort-Object -Unique)
  $qaItem.matched_event_count=$qaMatchedIds.Count
  $qaItem.query_reached_bound=($qaEvents.Count -eq 200)
  $qaItem.enforced_app_control_block_present=(($qaSpecification.label -eq 'applocker-exe-dll' -and $qaMatchedIds -contains 8004) -or ($qaSpecification.label -eq 'code-integrity' -and $qaMatchedIds -contains 3077))
 } catch { $qaItem.failure_type=$_.Exception.GetType().Name }
 $qaResults+=,$qaItem
}
ConvertTo-Json -InputObject $qaResults -Depth 4 -Compress
""".replace("__TARGET__", target).replace("__START__", started_utc)
    try:
        entries = json.loads(ps(code, "Exact-file security-event diagnostic", timeout=25))
        require(isinstance(entries, list) and len(entries) == 4, "Security-event diagnostic returned an unexpected shape")
        result["logs"] = []
        for entry in entries:
            require(entry.get("log") in {"applocker-exe-dll", "code-integrity", "defender", "smartscreen"}, "Unexpected security-event channel")
            item = {"log": entry["log"], "query_status": entry.get("query_status") if entry.get("query_status") in {"complete", "disabled", "unavailable"} else "unavailable"}
            for name in ("enabled", "query_reached_bound", "enforced_app_control_block_present"):
                if isinstance(entry.get(name), bool):
                    item[name] = entry[name]
            if type(entry.get("matched_event_count")) is int:
                item["matched_event_count"] = entry["matched_event_count"]
            item["event_ids"] = [value for value in entry.get("event_ids", []) if type(value) is int and 0 <= value <= 65535][:200]
            failure = entry.get("failure_type")
            if isinstance(failure, str) and re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,79}", failure):
                item["failure_type"] = failure
            result["logs"].append(item)
    except Exception as error:
        result["event_query_failure_type"] = type(error).__name__
    return result


def stop_owned(process):
    if process and process.poll() is None:
        import psutil
        try:
            children = psutil.Process(process.pid).children(recursive=True)
        except psutil.Error:
            children = []
        process.terminate()
        try:
            process.wait(timeout=8)
        except subprocess.TimeoutExpired:
            process.kill(); process.wait(timeout=5)
        for child in children:
            try:
                child.terminate()
            except psutil.NoSuchProcess:
                pass
        _, survivors = psutil.wait_procs(children, timeout=5)
        for child in survivors:
            try:
                child.kill()
            except psutil.NoSuchProcess:
                pass


def preflight(root):
    require(sys.platform == "win32", "Native Windows is required")
    require(os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted", "Refusing any non-hosted or real-user machine")
    require(os.environ.get("GITHUB_REPOSITORY") == REPO, "Unexpected repository")
    require(not os.environ.get("GH_TOKEN") and not os.environ.get("GITHUB_TOKEN"), "Upload/download token leaked into GUI step")
    temporary = Path(os.environ["RUNNER_TEMP"]).resolve()
    expected_name = "cath-windows-133-" + os.environ["GITHUB_RUN_ID"] + "-" + os.environ["GITHUB_RUN_ATTEMPT"]
    require(root.resolve().is_relative_to(temporary) and root.name == expected_name, "Unexpected private QA directory")
    require(ps("[Environment]::UserInteractive") == "True", "Runner session is not interactive")
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.GetProcessWindowStation.restype = wintypes.HANDLE
    user32.GetUserObjectInformationW.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]
    name = ctypes.create_unicode_buffer(256); length = wintypes.DWORD()
    require(user32.GetUserObjectInformationW(user32.GetProcessWindowStation(), 2, name, ctypes.sizeof(name), ctypes.byref(length)), "Window-station query failed")
    require(name.value.casefold() == "winsta0", "Runner lacks the interactive window station")
    user32.OpenInputDesktop.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    user32.OpenInputDesktop.restype = wintypes.HANDLE
    user32.CloseDesktop.argtypes = [wintypes.HANDLE]
    desktop = user32.OpenInputDesktop(0, False, 0x0001)
    require(bool(desktop), "No accessible input desktop")
    user32.CloseDesktop(desktop)
    av = defender_state()
    # Functional GUI QA retains the hosted image's existing AV baseline exactly.
    # This is not an antivirus-clearance test and never changes protections/exclusions.
    import psutil
    for process in psutil.process_iter(["name"]):
        require((process.info.get("name") or "").lower() not in {"cath-wallet.exe", "cath-wallet-rpc.exe", "cathd.exe"}, "Pre-existing CATH process on runner")
    return av


def internet_zone(path, required=False):
    stream = Path(str(path) + ":Zone.Identifier")
    if not stream.exists():
        require(not required, "Browser download lacks its Windows Internet-origin marker")
        return None
    marker = stream.read_bytes()
    require(len(marker) <= 8192 and re.search(rb"(?im)^ZoneId\s*=\s*[34]\s*$", marker), "Download has an unexpected Windows security zone")
    return marker


def extract(package, destination):
    destination.mkdir()
    with zipfile.ZipFile(package) as archive:
        entries = archive.infolist()
        require(len(entries) < 20000, "Archive contains too many entries")
        seen = set()
        for item in entries:
            name = PurePosixPath(item.filename)
            require(not name.is_absolute() and ".." not in name.parts and "\\" not in item.filename and ":" not in item.filename, "Unsafe archive path")
            require(item.filename.casefold() not in seen and (item.external_attr >> 16) & 0o170000 != 0o120000, "Duplicate or symlink archive entry")
            seen.add(item.filename.casefold())
        require(archive.testzip() is None, "ZIP integrity failure")
        archive.extractall(destination)
    marker = internet_zone(package)
    if marker is not None:
        for path in destination.rglob("*"):
            if path.is_file():
                Path(str(path) + ":Zone.Identifier").write_bytes(marker)
                require(internet_zone(path, required=True) == marker, "Extracted file lost its Windows Internet-origin marker")
    return {p.relative_to(destination).as_posix(): sha(p) for p in destination.rglob("*") if p.is_file()}


def download_old(root):
    target = root / OLD_NAME
    url = "https://lajkto.eu/cath/downloads/" + OLD_NAME
    with urllib.request.urlopen(url, timeout=45) as response, target.open("xb") as output:
        require(response.status == 200 and response.geturl() == url, "Unexpected baseline download response")
        count = 0
        while chunk := response.read(1024 * 1024):
            count += len(chunk); require(count < 200 * 1024 * 1024, "Baseline archive exceeds bound")
            output.write(chunk)
    require(sha(target) == OLD_SHA, "Public old package digest mismatch")
    # urllib does not add Attachment Manager metadata. Explicitly retain this
    # public HTTPS download's Internet origin before normal shell startup.
    Path(str(target) + ":Zone.Identifier").write_text("[ZoneTransfer]\nZoneId=3\nHostUrl=" + url + "\n", encoding="utf-8")
    return target


def native_login(path):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
    kernel.ReadFile.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = kernel.CreateFileW(str(path), 0x80000000, 7, None, 3, 0x80, None)
    require(handle != ctypes.c_void_p(-1).value, "Native login file unavailable")
    try:
        buffer = ctypes.create_string_buffer(512); count = wintypes.DWORD()
        require(kernel.ReadFile(handle, buffer, 512, ctypes.byref(count), None) and count.value < 512, "Native login read failed")
        pair = buffer.raw[:count.value].decode().strip().split(":", 1)
        require(len(pair) == 2 and len(pair[1]) >= 12, "Native login incomplete")
        return pair
    finally:
        kernel.CloseHandle(handle)


def rpc_client(port, pair):
    import requests
    from requests.auth import HTTPDigestAuth
    session = requests.Session(); session.trust_env = False; session.auth = HTTPDigestAuth(*pair)
    allowed = {"get_version", "create_wallet", "open_wallet", "get_address", "get_balance", "add_address_book", "get_address_book", "store", "close_wallet"}
    def call(method, params=None):
        require(method in allowed, "Forbidden QA RPC method")
        response = session.post(f"http://127.0.0.1:{port}/json_rpc", json={"jsonrpc": "2.0", "id": "qa", "method": method, "params": params or {}}, timeout=8)
        require(response.status_code == 200, "Authenticated RPC failed")
        value = response.json(); require("error" not in value and "result" in value, "RPC operation failed")
        return value["result"]
    return call


def create_fixture(root, bundle, walletdir, password, env):
    listener = socket.socket(); listener.bind(("127.0.0.1", 0)); port = listener.getsockname()[1]; listener.close()
    daemon = socket.socket(); daemon.bind(("127.0.0.1", 0)); daemonport = daemon.getsockname()[1]
    working = root / "fixture-session"; working.mkdir()
    executable = bundle / "cath-wallet-rpc.exe"
    require(sha(executable) == RPC_SHA, "Baseline native RPC changed")
    process = subprocess.Popen([str(executable), "--offline", "--non-interactive", "--wallet-dir", str(walletdir),
        "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", str(port), "--daemon-address", f"127.0.0.1:{daemonport}",
        "--rpc-ssl", "disabled", "--daemon-ssl", "disabled", "--log-file", "NUL", "--log-level", "0"], cwd=working, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        login = working / f"monero-wallet-rpc.{port}.login"
        call = None
        for _ in range(100):
            require(process.poll() is None, "Fixture RPC exited")
            if login.exists():
                try:
                    call = rpc_client(port, native_login(login)); call("get_version"); break
                except Exception:
                    call = None
            time.sleep(.2)
        require(call is not None, "Fixture RPC did not become ready")
        call("create_wallet", {"filename": "cath", "password": password, "language": "English"})
        address = call("get_address", {"account_index": 0})["address"]
        require(len(address) > 90 and call("get_balance", {"account_index": 0})["balance"] == 0, "Fixture is not an empty wallet")
        call("add_address_book", {"address": address, "description": "synthetic-windows-133-upgrade"})
        call("store"); call("close_wallet")
        return address
    finally:
        stop_owned(process); daemon.close()


class LocalUpdateFeed:
    def __init__(self, root, package, report):
        self.root, self.package = root, package
        self.requests = []; self.thumbprint = None; self.server = None; self.hosts_before = None; self.hosts_after = None
        self.server_started = False
        self.trust_attempted = False
        self.evidence = {"step": "not-started", "passed": [], "trust_store": "LocalMachine/Root"}
        report["https_fixture"] = self.evidence
        self.hosts = Path(os.environ["SystemRoot"]) / "System32/drivers/etc/hosts"

    def start(self):
        self.evidence["step"] = "existing-admin-token"
        require(ps("([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)", "Existing runner administrator-token check") == "True", "Fixture requires the runner's existing administrator token; elevation is not attempted")
        self.evidence["passed"].append("existing-admin-token")
        self.evidence["step"] = "certificate-generation"
        from cryptography import x509
        from cryptography.hazmat.primitives import hashes, serialization
        from cryptography.hazmat.primitives.asymmetric import rsa
        from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID
        now = datetime.datetime.now(datetime.timezone.utc)
        key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "CATH disposable Windows QA CA")])
        cert = (x509.CertificateBuilder().subject_name(subject).issuer_name(subject).public_key(key.public_key())
                .serial_number(x509.random_serial_number()).not_valid_before(now-datetime.timedelta(minutes=5)).not_valid_after(now+datetime.timedelta(hours=3))
                .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
                .add_extension(x509.KeyUsage(digital_signature=False, content_commitment=False, key_encipherment=False,
                                            data_encipherment=False, key_agreement=False, key_cert_sign=True,
                                            crl_sign=True, encipher_only=False, decipher_only=False), critical=True).sign(key, hashes.SHA256()))
        serverkey = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        servercert = (x509.CertificateBuilder().subject_name(x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "lajkto.eu")]))
                      .issuer_name(subject).public_key(serverkey.public_key()).serial_number(x509.random_serial_number())
                      .not_valid_before(now-datetime.timedelta(minutes=5)).not_valid_after(now+datetime.timedelta(hours=3))
                      .add_extension(x509.SubjectAlternativeName([x509.DNSName("lajkto.eu")]), critical=False)
                      .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), critical=False).sign(key, hashes.SHA256()))
        self.thumbprint = cert.fingerprint(hashes.SHA1()).hex()
        ca_path = self.root / "qa-root.cer"; ca_path.write_bytes(cert.public_bytes(serialization.Encoding.DER))
        certpath = self.root / "qa-server.pem"; certpath.write_bytes(servercert.public_bytes(serialization.Encoding.PEM))
        keypath = self.root / "qa-server-key.pem"; keypath.write_bytes(serverkey.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
        self.evidence["step"] = "ca-absence-check"
        store_path = "Cert:\\LocalMachine\\Root\\" + self.thumbprint
        present = trust_ps("Test-Path -Path '" + store_path + "' -ErrorAction Stop", "ca-absence-check", self.evidence)
        require(present is False, "Exact QA CA already exists; refusing to alter it")
        self.evidence["step"] = "ca-import"
        # Set before the import so cleanup also covers a partial import/timeout.
        self.trust_attempted = True
        certificate_path = str(ca_path).replace("'", "''")
        imported = trust_ps("$qaCertificateFile='" + certificate_path + "'; "
                            + "$qaFileDriveReady=$false; $qaInputDrive=[IO.Path]::GetPathRoot($qaCertificateFile).TrimEnd('\\').TrimEnd(':'); "
                            + "Get-PSDrive -Name $qaInputDrive -PSProvider FileSystem -ErrorAction Stop | Out-Null; $qaFileDriveReady=$true; "
                            + "$qaFileExists=[IO.File]::Exists($qaCertificateFile); if (-not $qaFileExists) { throw 'QA public certificate file is absent' }; "
                            + "Import-Certificate -FilePath '" + certificate_path
                            + "' -CertStoreLocation 'Cert:\\LocalMachine\\Root' -Confirm:$false -ErrorAction Stop "
                            + "| ForEach-Object { $_.Thumbprint }", "ca-import", self.evidence)
        require(isinstance(imported, str) and imported.lower() == self.thumbprint, "Imported QA CA identity mismatch")
        self.evidence["step"] = "ca-thumbprint-verification"
        observed = trust_ps("(Get-Item -Path '" + store_path + "' -ErrorAction Stop).Thumbprint", "ca-thumbprint-verification", self.evidence)
        require(isinstance(observed, str) and observed.lower() == self.thumbprint, "Stored QA CA identity mismatch")
        self.evidence["passed"].append("ca-import-and-thumbprint-verification")
        self.evidence["step"] = "temporary-hosts-entry"
        self.hosts_before = self.hosts.read_bytes()
        require(not re.search(rb"(?im)^\s*[^#\r\n]+\blajkto\.eu\b", self.hosts_before), "Runner already has a lajkto host override")
        self.hosts_after = self.hosts_before + b"\r\n127.0.0.1 lajkto.eu # CATH disposable runner QA\r\n"
        self.hosts.write_bytes(self.hosts_after)
        owner = self
        class Handler(http.server.BaseHTTPRequestHandler):
            def do_POST(self):
                self.send_error(503)
            def do_GET(self):
                if self.path == "/cath/mainnet/":
                    body = ('<html data-cath-disposable-qa="1"><a href="/cath/downloads/' + NEW_NAME + '">Windows 1.0.33</a><a href="/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage">Different platform</a></html>').encode()
                    owner.requests.append({"route": "update-feed", "browser": False})
                    self.send_response(200); self.send_header("Content-Type", "text/html"); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
                elif self.path == "/cath/downloads/" + NEW_NAME and owner.package is not None:
                    browser = "Mozilla/" in self.headers.get("User-Agent", "")
                    entry = {"route": "candidate-download", "browser": browser, "bytes_served": 0}; owner.requests.append(entry)
                    self.send_response(200); self.send_header("Content-Type", "application/zip")
                    self.send_header("Content-Disposition", 'attachment; filename="' + NEW_NAME + '"'); self.send_header("Content-Length", str(NEW_SIZE)); self.end_headers()
                    try:
                        with owner.package.open("rb") as handle:
                            while chunk := handle.read(1024*1024):
                                self.wfile.write(chunk); entry["bytes_served"] += len(chunk)
                    except (BrokenPipeError, ConnectionResetError):
                        pass
                else:
                    self.send_error(404)
            def log_message(self, *_):
                pass
        self.evidence["step"] = "loopback-https-listener"
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 443), Handler)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); context.load_cert_chain(certpath, keypath)
        self.server.socket = context.wrap_socket(self.server.socket, server_side=True)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.server_started = True
        require(socket.gethostbyname("lajkto.eu") == "127.0.0.1", "Disposable hostname override not effective")
        self.evidence["passed"].append("loopback-https-listener")
        self.evidence["step"] = "ready"

    def verify_https(self):
        self.evidence["step"] = "verified-https-request"
        context = ssl.create_default_context()
        require(context.verify_mode == ssl.CERT_REQUIRED and context.check_hostname, "TLS verification is not enabled")
        connection = http.client.HTTPSConnection("lajkto.eu", 443, context=context, timeout=10)
        try:
            connection.connect()
            require(connection.sock.getpeername()[0] == "127.0.0.1", "HTTPS preflight connected outside the fixture")
            connection.request("GET", "/cath/mainnet/")
            response = connection.getresponse(); body = response.read(16385)
            require(response.status == 200 and len(body) <= 16384 and b'data-cath-disposable-qa="1"' in body, "Verified HTTPS fixture response mismatch")
        finally:
            connection.close()
        self.evidence["passed"].append("default-trust-and-hostname-verified-https")
        self.evidence["step"] = "ready"

    def close(self):
        failures = []
        def cleanup(label, action):
            try:
                action()
                self.evidence.setdefault("cleanup_passed", []).append(label)
            except Exception as error:
                item = {"step": label, "failure_type": type(error).__name__}
                if isinstance(error, QAError):
                    item["failure"] = str(error)
                failures.append(item)
        def stop_server():
            if self.server:
                if self.server_started:
                    self.server.shutdown()
                self.server.server_close()
        def restore_hosts():
            if self.hosts_after is not None:
                require(self.hosts.read_bytes() == self.hosts_after, "Hosts changed concurrently; refusing blind restore")
                self.hosts.write_bytes(self.hosts_before)
                require(self.hosts.read_bytes() == self.hosts_before, "Hosts restoration verification failed")
        def remove_trust():
            if self.trust_attempted:
                store_path = "Cert:\\LocalMachine\\Root\\" + self.thumbprint
                removed = trust_ps("if (Test-Path -Path '" + store_path
                             + "') { Remove-Item -Path '" + store_path + "' -Confirm:$false -ErrorAction Stop }; "
                             + "Test-Path -Path '" + store_path + "' -ErrorAction Stop", "ca-removal-and-absence-check", self.evidence)
                require(removed is False, "QA CA remains in the trust store")
        cleanup("loopback-listener-close", stop_server)
        cleanup("original-hosts-restore", restore_hosts)
        if self.trust_attempted:
            cleanup("exact-ca-remove-and-verify-absent", remove_trust)
        else:
            self.evidence.setdefault("cleanup_skipped", []).append("ca-removal-no-import-attempted")
        for name in ("qa-root.cer", "qa-server.pem", "qa-server-key.pem"):
            cleanup("delete-" + name, lambda name=name: (self.root / name).unlink(missing_ok=True))
        if failures:
            self.evidence["cleanup_failures"] = failures
            raise QAError("Disposable HTTPS fixture cleanup did not complete")


def https_fixture_preflight(root, report):
    # Keep generate's required-new root absent. No wallet/package is needed.
    with tempfile.TemporaryDirectory(prefix=root.name + "-https-preflight-", dir=root.parent) as directory:
        fixture = LocalUpdateFeed(Path(directory), None, report)
        try:
            fixture.start()
            fixture.verify_https()
        finally:
            primary_error = sys.exc_info()[0] is not None
            try:
                fixture.close()
            except Exception:
                if not primary_error:
                    raise


class WalletGui:
    def __init__(self, executable, env, evidence, *, title_re=".*CATH Wallet.*", startup_timeout=40, receipt_directory=None, public_capture=None):
        from pywinauto import Desktop
        self.process = None
        self.rpc_processes = {}
        receipt_file = (receipt_directory or executable.parent.parent) / "shell-wallet-receipt.json"
        require(not receipt_file.exists(), "Shell launch receipt already exists")
        started = time.monotonic()
        started_utc = datetime.datetime.now(datetime.timezone.utc).isoformat()
        launcher = subprocess.Popen([sys.executable, str(Path(__file__).resolve()), "--shell-child", str(executable), "--pid-file", str(receipt_file)],
                                    cwd=executable.parent, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            require(startup_timeout in (40, 120), "Unexpected normal shell timeout")
            evidence["startup_timeout_seconds"] = startup_timeout
            deadline = time.monotonic() + startup_timeout
            receipt = {}
            while time.monotonic() < deadline:
                if receipt_file.exists():
                    receipt = json.loads(receipt_file.read_text(encoding="ascii"))
                if receipt.get("status") == "child-pid-returned" or launcher.poll() is not None:
                    break
                time.sleep(.2)
            if receipt_file.exists():
                receipt = json.loads(receipt_file.read_text(encoding="ascii"))
            # The private launcher receipt also contains its owned PID. Only this
            # fixed metadata allowlist is copied into the public QA result.
            allowed_states = {"launcher-starting", "shell-execute-pending", "shell-execute-failed",
                              "shell-returned-no-process", "process-id-unavailable", "child-pid-returned", "launcher-exception"}
            allowed_phases = {"api-setup", "com-initialization", "shell-execute", "process-id", "complete"}
            if receipt.get("status") in allowed_states:
                evidence["status"] = receipt["status"]
            if receipt.get("phase") in allowed_phases:
                evidence["phase"] = receipt["phase"]
            for name in ("shell_call_returned", "child_pid_returned", "shell_result", "process_handle_returned",
                         "com_initialized", "com_uninitialized", "session_query_ok", "window_station_winsta0",
                         "thread_desktop_query_ok", "input_desktop_query_ok", "thread_is_input_desktop", "shell_window_available"):
                if isinstance(receipt.get(name), bool):
                    evidence[name] = receipt[name]
            for name in ("win32_error", "hinst_app", "process_id_win32_error", "exception_win32_error", "com_init_hresult", "process_session_id"):
                if type(receipt.get(name)) is int:
                    evidence[name] = receipt[name]
            for name in ("thread_desktop", "input_desktop"):
                if receipt.get(name) in {"Default", "Winlogon", "other"}:
                    evidence[name] = receipt[name]
            for name in ("exception_type", "desktop_probe_failure_type"):
                exception_type = receipt.get(name)
                if isinstance(exception_type, str) and re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,79}", exception_type):
                    evidence[name] = exception_type
            evidence.update(elapsed_ms=round((time.monotonic() - started) * 1000),
                            launcher_exit_code=launcher.poll(), launcher_still_running=launcher.poll() is None)
            if receipt.get("status") != "child-pid-returned":
                thread_id = receipt.get("thread_id")
                if type(thread_id) is int and thread_id > 0:
                    after = shell_desktop_indicators(launcher.pid, thread_id)
                    after.pop("thread_id", None)
                    after["observed_from_parent_after_wait"] = True
                    evidence["desktop_after_wait"] = after
                indicators = launch_window_indicators(launcher.pid, executable)
                evidence["window_indicators"] = indicators
                if launcher.poll() is None and receipt.get("status") == "shell-execute-pending":
                    evidence["outcome"] = ("security-ui-pending" if indicators["open_file_security_warning_visible"]
                                           or indicators["smartscreen_window_visible"] else "shell-call-pending")
                    if public_capture is not None:
                        evidence["public_desktop_capture"] = public_capture()
                else:
                    evidence["outcome"] = evidence.get("status", "launcher-returned-no-receipt")
                if executable.name.casefold() == "cath-wallet.exe":
                    evidence["file_security"] = file_security_diagnostics(executable, started_utc)
                raise QAError("Normal shell startup did not return a child PID; inspect sanitized launcher receipt")
            self.process = NativeChild(int(receipt["pid"]))
            require(launcher.wait(timeout=5) == 0, "Normal shell helper failed")
            final_receipt = json.loads(receipt_file.read_text(encoding="ascii"))
            require(final_receipt.get("com_uninitialized") is True, "Normal shell COM cleanup did not complete")
            evidence["com_uninitialized"] = True
            evidence["launcher_exit_code"] = 0
            evidence["launcher_still_running"] = False
            verify_child_environment(self.process.pid)
            self.window = Desktop(backend="uia").window(process=self.process.pid, title_re=title_re)
            self.window.wait("visible enabled ready", timeout=40)
            self.window = self.window.wrapper_object()
            self.window.set_focus()
            foreground = ctypes.windll.user32.GetForegroundWindow
            foreground.restype = wintypes.HWND
            require(foreground() == self.window.handle, "Actual wallet window cannot receive foreground input")
            evidence.update(outcome="actual-wallet-window-ready", actual_window_visible=True,
                            foreground_verified=True, child_environment_verified=True)
        except Exception as error:
            evidence["startup_failure_type"] = type(error).__name__
            stop_owned(self.process)
            raise
        finally:
            stop_owned(launcher)
            receipt_file.unlink(missing_ok=True)
            receipt_file.with_suffix(".tmp").unlink(missing_ok=True)

    def find(self, label, kind=None, scroll=False):
        for _ in range(14 if scroll else 1):
            for item in self.window.descendants():
                if item.element_info.name == label and (not kind or item.element_info.control_type == kind) and item.is_visible() and item.is_enabled():
                    return item
            if scroll:
                from pywinauto import mouse
                self.window.set_focus(); rect = self.window.rectangle()
                mouse.scroll(coords=(int(rect.left+rect.width()*.8), int(rect.top+rect.height()*.7)), wheel_dist=6 if _ < 3 else -3)
                time.sleep(.25)
        raise QAError("Required actual GUI control is unavailable")

    def click(self, label, scroll=False):
        control = self.find(label, "Button", scroll)
        # Standard accessibility action on the actual unmodified application.
        control.invoke()
        time.sleep(.35)

    def capture(self, path):
        # Called only after actual synthetic receive/update page assertions.
        self.window.set_focus()
        require(self.window.is_visible(), "Synthetic wallet window is not visible for capture")
        picture = self.window.capture_as_image()
        require(picture.width >= 400 and picture.height >= 300, "Synthetic wallet capture is incomplete")
        picture.save(path, format="PNG")
        return {"file": path.name, "sha256": sha(path), "width": picture.width, "height": picture.height}

    def unlock(self, password, walletdir, expected_address):
        from pywinauto import actionlogger
        actionlogger.disable()
        self.click("Otevřít peněženku")
        field = self.find("Heslo peněženky", "Edit")
        try:
            field.set_edit_text(password)
        except Exception:
            field.set_focus(); field.type_keys(password, with_spaces=True, set_foreground=True)
        self.click("Odemknout peněženku")
        call = None
        for _ in range(120):
            require(self.process.poll() is None, "Wallet exited during actual GUI unlock")
            for login in walletdir.glob(".session-*/monero-wallet-rpc.*.login"):
                match = re.fullmatch(r"monero-wallet-rpc\.([0-9]+)\.login", login.name)
                if not match:
                    continue
                try:
                    import psutil
                    port = int(match[1])
                    children = {p.pid: p for p in psutil.Process(self.process.pid).children(recursive=True)
                                if p.name().lower() == "cath-wallet-rpc.exe"}
                    owners = [c.pid for c in psutil.net_connections(kind="tcp")
                              if c.status == psutil.CONN_LISTEN and c.laddr.port == port
                              and c.laddr.ip == "127.0.0.1" and c.pid in children]
                    require(len(owners) == 1, "Wallet RPC listener is not owned by the active GUI")
                    rpc_pid = owners[0]
                    verify_child_environment(rpc_pid)
                    candidate = rpc_client(port, native_login(login))
                    if candidate("get_address", {"account_index": 0})["address"] == expected_address:
                        self.rpc_processes[rpc_pid] = children[rpc_pid].create_time()
                        call = candidate; break
                except Exception:
                    pass
            if call:
                break
            time.sleep(.25)
        require(call is not None, "GUI did not unlock the expected synthetic wallet")
        entries = call("get_address_book", {"entries": []})["entries"]
        require(len(entries) == 1 and entries[0]["address"] == expected_address and entries[0]["description"] == "synthetic-windows-133-upgrade", "GUI session lost synthetic contact")
        require(call("get_balance", {"account_index": 0})["balance"] == 0, "GUI session balance differs from empty fixture")
        self.click("Přijmout")
        # RPC identity alone is insufficient: require the actual receive page too.
        self.find(expected_address)
        return call

    def close(self):
        if self.process.poll() is None:
            self.window.close()
            self.process.wait(timeout=15)
        import psutil
        deadline = time.monotonic() + 10
        while True:
            remaining = []
            for pid, created in self.rpc_processes.items():
                try:
                    process = psutil.Process(pid)
                    if process.is_running() and process.create_time() == created:
                        remaining.append(pid)
                except psutil.NoSuchProcess:
                    pass
            if not remaining:
                break
            require(time.monotonic() < deadline, "Closed GUI left its wallet RPC running")
            time.sleep(.2)


def system_startup_preflight(root, report):
    """Check the same shell API using the installed OS Notepad without edits."""
    evidence = {"status": "pending", "system_program": "notepad.exe", "internet_zone_modified": False, "launcher": {}}
    report["system_shell_baseline"] = evidence
    executable = folder(0x24) / "System32" / "notepad.exe"  # CSIDL_WINDOWS; no PATH lookup or copied executable.
    require(executable.is_file(), "Installed OS Notepad is unavailable")
    evidence["system_executable_sha256"] = sha(executable)
    # Keep the launch receipt in an owned temporary location, never System32.
    with tempfile.TemporaryDirectory(prefix=root.name + "-system-startup-", dir=root.parent) as directory:
        gui = None
        try:
            gui = WalletGui(executable, clean_environment(), evidence["launcher"], title_re=".*Notepad.*",
                            receipt_directory=Path(directory))
            gui.close(); gui = None
            evidence.update(status="pass", actual_window_visible=True, normal_window_closed=True)
        except Exception:
            evidence["status"] = "failed"
            raise
        finally:
            if gui:
                stop_owned(gui.process)


def capture_public_startup_desktop(root, dataroot, owner):
    """One disposable-desktop diagnostic before keys, passwords or private bytes."""
    try:
        require(os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
                "Desktop diagnostic requires the disposable hosted runner")
        require(not root.exists(), "Private receiving directory exists before public desktop capture")
        require((dataroot / "disposable-qa-owner.txt").read_text(encoding="ascii") == owner,
                "Public desktop diagnostic profile ownership mismatch")
        require(not list(dataroot.rglob("*.keys")), "Wallet keys exist before public desktop capture")
        from PIL import ImageGrab
        picture = ImageGrab.grab(all_screens=True)
        require(picture.width > 0 and picture.height > 0, "Public desktop capture is empty")
        path = root.with_name(root.name + "-startup-desktop.png")
        require(not path.exists(), "Public desktop diagnostic already exists")
        picture.save(path, format="PNG")
        return {"status": "captured", "file": path.name, "sha256": sha(path), "width": picture.width,
                "height": picture.height, "before_private_handoff": True, "before_wallet_keys": True,
                "password_entered": False, "security_ui_accepted": False}
    except Exception as error:
        return {"status": "unavailable", "failure_type": type(error).__name__}


def public_startup_preflight(root, report):
    """Probe the exact public .31 shell path before requesting private bytes."""
    import winreg
    evidence = {"status": "pending", "public_package_sha256": OLD_SHA, "normal_mode": True,
                "password_entered": False, "screenshots_taken": False, "launcher": {}}
    report["public_baseline_startup"] = evidence
    require(report.get("system_shell_baseline", {}).get("status") == "pass", "System shell baseline has not passed")
    with tempfile.TemporaryDirectory(prefix=root.name + "-public-startup-", dir=root.parent) as directory:
        temporary = Path(directory)
        package = download_old(temporary)
        extract(package, temporary / "installed-old")
        evidence["exact_public_package_verified"] = True
        dataroot = folder(0x1C) / "Catholic Coin" / "CATH Wallet"
        regpath = r"Software\Catholic Coin"
        require(not dataroot.exists(), "Public startup probe found an existing CATH profile")
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, regpath):
                raise QAError("Public startup probe found existing CATH settings")
        except FileNotFoundError:
            pass
        owner = os.environ["GITHUB_RUN_ID"] + ":" + os.environ["GITHUB_RUN_ATTEMPT"] + ":public-startup"
        marker = dataroot / "disposable-qa-owner.txt"
        gui = None; owned = False
        try:
            dataroot.mkdir(parents=True)
            marker.write_text(owner, encoding="ascii"); owned = True
            for section, name, value, typ in [("interface", "language", "cs", winreg.REG_SZ),
                                              ("security", "showPostQuantumReminder", 0, winreg.REG_DWORD),
                                              ("updates", "automatic", 0, winreg.REG_DWORD),
                                              ("node", "runAtWalletStartup", 0, winreg.REG_DWORD)]:
                with winreg.CreateKey(winreg.HKEY_CURRENT_USER, regpath + "\\CATH Wallet\\" + section) as key:
                    winreg.SetValueEx(key, name, 0, typ, value)
            # One bounded extension after the installed OS control succeeded;
            # the full old/new wallet upgrade still uses its existing timeout.
            gui = WalletGui(temporary / "installed-old/CATH-Wallet/cath-wallet.exe", clean_environment(), evidence["launcher"],
                            startup_timeout=120, public_capture=lambda: capture_public_startup_desktop(root, dataroot, owner))
            require(not list(dataroot.rglob("*.keys")), "Public startup probe unexpectedly created wallet keys")
            evidence["native_wallet_keys_created"] = False
            gui.close(); gui = None
            evidence.update(status="pass", actual_window_visible=True, normal_window_closed=True,
                            internet_origin_marker_preserved=True)
        except Exception:
            evidence["status"] = "failed"
            evidence["screenshots_taken"] = evidence["launcher"].get("public_desktop_capture", {}).get("status") == "captured"
            raise
        finally:
            primary_error = sys.exc_info()[0] is not None
            failures = []
            def cleanup(label, action):
                try:
                    action(); evidence.setdefault("cleanup_passed", []).append(label)
                except Exception as error:
                    failures.append({"operation": label, "failure_type": type(error).__name__})
            def delete_reg(path):
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path, 0, winreg.KEY_ALL_ACCESS) as key:
                    children = []
                    while True:
                        try:
                            children.append(winreg.EnumKey(key, len(children)))
                        except OSError:
                            break
                for name in children:
                    delete_reg(path + "\\" + name)
                winreg.DeleteKey(winreg.HKEY_CURRENT_USER, path)
            def remove_settings():
                require(marker.read_text(encoding="ascii") == owner, "Public startup profile ownership mismatch")
                try:
                    delete_reg(regpath)
                except FileNotFoundError:
                    pass
                try:
                    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, regpath):
                        raise QAError("Public startup settings remain after cleanup")
                except FileNotFoundError:
                    pass
            def remove_profile():
                require(marker.read_text(encoding="ascii") == owner, "Public startup profile ownership mismatch")
                shutil.rmtree(dataroot)
                require(not dataroot.exists(), "Public startup profile remains after cleanup")
            if gui:
                cleanup("stop-owned-public-gui", lambda: stop_owned(gui.process))
            if owned:
                cleanup("remove-created-public-settings", remove_settings)
                cleanup("remove-owned-public-profile", remove_profile)
            if failures:
                evidence.update(status="failed", cleanup_failures=failures)
                if not primary_error:
                    raise QAError("Public startup probe cleanup did not complete")


def run(root, report):
    import winreg
    report["phase"] = "environment-preflight"
    av_before = preflight(root)
    report["defender_before"] = av_before
    report["antivirus_clearance_claimed"] = False
    report["passed"].append("hosted-desktop-preflight-and-defender-baseline-recorded")
    report["phase"] = "package-provenance"
    newzip = root / NEW_NAME
    require(newzip.stat().st_size == NEW_SIZE and sha(newzip) == NEW_SHA, "Private candidate digest mismatch")
    oldzip = download_old(root)
    oldmanifest = extract(oldzip, root / "installed-old")
    newmanifest = extract(newzip, root / "verified-new")
    require(oldmanifest.keys() == newmanifest.keys(), "Package paths changed")
    require([p for p in oldmanifest if oldmanifest[p] != newmanifest[p]] == ["CATH-Wallet/cath-wallet.exe"], "Unexpected package change")
    require(newmanifest["CATH-Wallet/cath-wallet-rpc.exe"] == RPC_SHA, "Candidate RPC changed")
    report["passed"].append("exact-package-provenance")
    dataroot = folder(0x1C) / "Catholic Coin" / "CATH Wallet"
    walletdir = dataroot / "native-mainnet"
    require(not dataroot.exists(), "Runner already contains a normal CATH profile")
    regpath = r"Software\Catholic Coin"
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, regpath):
            raise QAError("Runner already contains normal CATH settings")
    except FileNotFoundError:
        pass
    walletdir.mkdir(parents=True)
    (dataroot / "disposable-qa-owner.txt").write_text(os.environ["GITHUB_RUN_ID"])
    for section, name, value, typ in [("interface", "language", "cs", winreg.REG_SZ), ("security", "showPostQuantumReminder", 0, winreg.REG_DWORD), ("updates", "automatic", 0, winreg.REG_DWORD)]:
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, regpath + "\\CATH Wallet\\" + section) as key:
            winreg.SetValueEx(key, name, 0, typ, value)
    env = clean_environment(); password = secrets.token_hex(24)
    oldbundle = root / "installed-old/CATH-Wallet"
    report["phase"] = "synthetic-wallet-creation"
    address = create_fixture(root, oldbundle, walletdir, password, env)
    keypath = walletdir / "cath.keys"; key_hash = sha(keypath); file_id = keypath.stat().st_ino
    report["passed"].append("old-offline-synthetic-wallet-created")
    feed = LocalUpdateFeed(root, newzip, report); gui = None; browser = None
    downloads = folder(0x28) / "Downloads"; downloads.mkdir(exist_ok=True)
    downloaded = downloads / NEW_NAME
    require(not downloaded.exists(), "Candidate already exists in browser downloads")
    try:
        report["phase"] = "disposable-https-fixture"
        feed.start()
        feed.verify_https()
        feed.requests.clear()  # The later update assertion must come from the GUI.
        report["phase"] = "old-normal-gui-unlock"
        launch = {"stage": "old-normal-gui"}; report.setdefault("launches", []).append(launch)
        gui = WalletGui(oldbundle / "cath-wallet.exe", env, launch)
        gui.unlock(password, walletdir, address)
        report.setdefault("screenshots", []).append(gui.capture(root / "results/01-old-receive.png"))
        report["passed"].append("old-normal-gui-unlock-and-visible-address")
        report["phase"] = "old-gui-update-check"
        gui.click("Nastavení")
        gui.find("Nainstalovaná verze 1.0.31", scroll=True)
        gui.click("Zkontrolovat aktualizace", scroll=True)
        for _ in range(60):
            try:
                gui.find("Je dostupná verze 1.0.33.", scroll=True); break
            except QAError:
                time.sleep(.25)
        else:
            raise QAError("Old actual updater did not offer the Windows candidate")
        require(any(r["route"] == "update-feed" for r in feed.requests), "Updater made no request to fixture feed")
        report["screenshots"].append(gui.capture(root / "results/02-old-update-offer.png"))
        # Initialize the runner's existing Edge normally; no replacement protocol handler.
        edges = [Path("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"), Path("C:/Program Files/Microsoft/Edge/Application/msedge.exe")]
        edge = next((p for p in edges if p.is_file()), None)
        require(edge is not None, "Runner Edge browser unavailable")
        browser = subprocess.Popen([str(edge), "--no-first-run", "--no-default-browser-check", "about:blank"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        report["phase"] = "actual-browser-download"
        gui.window.set_focus(); gui.click("Otevřít oficiální stažení", scroll=True)
        deadline = time.monotonic() + 180
        while time.monotonic() < deadline:
            if downloaded.exists() and downloaded.stat().st_size == NEW_SIZE:
                try:
                    if sha(downloaded) == NEW_SHA:
                        break
                except OSError:
                    pass
            time.sleep(.5)
        else:
            raise QAError("Actual browser did not complete exact ZIP download; no security warning bypass")
        require(any(r["route"] == "candidate-download" and r["browser"] and r["bytes_served"] == NEW_SIZE for r in feed.requests), "No complete browser-origin candidate transfer")
        internet_zone(downloaded, required=True)
        report["passed"].append("old-gui-updater-opened-browser-and-exact-download")
        report["phase"] = "portable-package-replacement"
        gui.close(); gui = None
        require(sha(keypath) == key_hash and keypath.stat().st_ino == file_id, "Old GUI changed fixture key identity")
        downloadedmanifest = extract(downloaded, root / "downloaded-update")
        require(downloadedmanifest == newmanifest, "Browser download extraction differs from exact candidate")
        replacement = root / "downloaded-update/CATH-Wallet"
        # Portable Windows update: replace program files after the old app closes.
        oldbundle.rename(root / "previous-program-files")
        shutil.move(str(replacement), str(oldbundle))
        report["phase"] = "new-normal-gui-unlock"
        launch = {"stage": "new-normal-gui"}; report.setdefault("launches", []).append(launch)
        gui = WalletGui(oldbundle / "cath-wallet.exe", env, launch)
        gui.unlock(password, walletdir, address)
        report["screenshots"].append(gui.capture(root / "results/03-new-receive.png"))
        gui.click("Nastavení"); gui.find("Nainstalovaná verze 1.0.33", scroll=True)
        report["passed"].append("new-normal-gui-unlock-same-wallet-contact-and-visible-address")
        gui.close(); gui = None
        require(sha(keypath) == key_hash and keypath.stat().st_ino == file_id, "Upgrade changed the key file")
        av_after = defender_state()
        report["defender_after"] = av_after
        require(av_after == av_before, "Defender state changed during test")
        report.update(status="pass", phase="complete", same_key_sha256=True, same_key_file_identity=True, same_address=True, same_contact=True,
                      browser_download_sha256=NEW_SHA, native_gui_plugin="windows", normal_mode=True, layout_test_used=False,
                      source_endpoint="TLS fixture inside disposable VM", public_production_feed_tested=False,
                      signed_or_relayed_transactions=False, defender_unchanged=True,
                      internet_origin_marker_preserved=True, normal_shell_startup=True, child_environment_verified=True,
                      rpc_listener_owned_by_active_gui=True, old_gui_rpc_closed_before_upgrade=True)
    finally:
        primary_error = sys.exc_info()[0] is not None
        cleanup_errors = []
        def cleanup(label, action):
            try:
                action()
            except Exception as error:
                item = {"operation": label, "failure_type": type(error).__name__}
                if isinstance(error, QAError):
                    item["failure"] = str(error)
                cleanup_errors.append(item)
        def remove_profile():
            require((dataroot / "disposable-qa-owner.txt").read_text() == os.environ["GITHUB_RUN_ID"], "Synthetic-profile ownership marker mismatch")
            shutil.rmtree(dataroot)
        def delete_reg(path):
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path, 0, winreg.KEY_ALL_ACCESS) as key:
                children = []
                while True:
                    try:
                        children.append(winreg.EnumKey(key, len(children)))
                    except OSError:
                        break
            for name in children:
                delete_reg(path + "\\" + name)
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, path)
        if gui:
            cleanup("stop-owned-gui", lambda: stop_owned(gui.process))
        cleanup("stop-owned-browser", lambda: stop_owned(browser))
        cleanup("https-fixture-teardown", feed.close)
        cleanup("remove-downloaded-candidate", lambda: downloaded.unlink(missing_ok=True))
        cleanup("remove-owned-synthetic-profile", remove_profile)
        cleanup("remove-created-settings", lambda: delete_reg(regpath))
        if cleanup_errors:
            report["cleanup_failures"] = cleanup_errors
            if not primary_error:
                raise QAError("QA cleanup did not complete")


def main():
    if "--shell-child" in sys.argv:
        parser = argparse.ArgumentParser(); parser.add_argument("--shell-child", type=Path, required=True); parser.add_argument("--pid-file", type=Path, required=True)
        args = parser.parse_args()
        try:
            shell_child(args.shell_child, args.pid_file)
        except Exception:
            raise SystemExit(1)
        return
    parser = argparse.ArgumentParser(); parser.add_argument("--directory", type=Path, required=True)
    parser.add_argument("--preflight-only", action="store_true")
    args = parser.parse_args(); root = args.directory
    if args.preflight_only:
        # Intentionally do not create the QA directory: generate owns its
        # exclusive creation after desktop and disposable HTTPS setup are proven.
        result = {"preflight": "blocked", "phase": "environment-preflight", "antivirus_clearance_claimed": False}
        try:
            state = preflight(root)
            result["defender_before"] = state
            result["phase"] = "https-fixture-setup-and-teardown"
            https_fixture_preflight(root, result)
            result["phase"] = "installed-os-shell-startup"
            system_startup_preflight(root, result)
            result["phase"] = "public-baseline-normal-startup"
            public_startup_preflight(root, result)
            result["defender_after"] = defender_state()
            result["defender_unchanged"] = result["defender_after"] == state
            require(result["defender_unchanged"], "Defender state changed during preflight")
            require(not root.exists(), "HTTPS preflight created the future private candidate directory")
            result.update(preflight="pass", phase="complete")
        except Exception as error:
            result["failure_type"] = type(error).__name__
            if isinstance(error, QAError):
                result["failure"] = str(error)
        finally:
            if "defender_before" in result and "defender_after" not in result:
                try:
                    result["defender_after"] = defender_state()
                    result["defender_unchanged"] = result["defender_after"] == result["defender_before"]
                except Exception:
                    result["defender_after_unavailable"] = True
        print(json.dumps(result))
        raise SystemExit(0 if result["preflight"] == "pass" else 1)
    report = {"scope": "Exact Windows normal-mode GUI upgrade in disposable GitHub runner", "status": "blocked", "passed": [], "public_release": False}
    try:
        run(root, report)
    except Exception as error:
        report["status"] = "blocked" if report.get("phase") == "environment-preflight" else "failed"
        report["failure_type"] = type(error).__name__
        if isinstance(error, QAError):
            report["failure"] = str(error)
    finally:
        if "defender_before" in report and "defender_after" not in report:
            try:
                report["defender_after"] = defender_state()
                report["defender_unchanged"] = report["defender_after"] == report["defender_before"]
            except Exception:
                report["defender_after_unavailable"] = True
        (root / "results").mkdir(exist_ok=True)
        (root / "results/normal-gui-upgrade.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report["status"] == "pass" else 1)


if __name__ == "__main__":
    main()
