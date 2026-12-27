# Security note

The locally produced unsigned MinGW executable was quarantined by Kaspersky as `Trojan.Win32.Generic`.
It is excluded from Git commits and releases until the exact detection is reviewed with Kaspersky and the artifact is rebuilt in a trusted Windows CI environment.

The committed source contains no network client, downloader, script engine, registry persistence, process injection, or shell execution code. The current Windows entry point creates a GUI window and a single-instance mutex.
