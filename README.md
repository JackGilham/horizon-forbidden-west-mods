# Untimed Arena Medals

Win Arena challenges in Horizon Forbidden West Complete Edition to earn the usual unclaimed rewards at any finish time. The mod hides the in-fight clock and the game still records the actual finish time.

Version 1.1.0 supports the original Steam 1.5.80.0 game executable. It requires Native Loader 1.1 or DecimaLoader 1.0.0. See the [installation instructions](native/package/README.txt) for manual and Vortex setup.

## Build

From the repository root, run this command with Python 3 and [Zig 0.14.1 for Windows x64](https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip).

```powershell
python native/package.py "C:\path\to\zig.exe"
```

The build creates `Untimed Arena Medals.zip` in the repository root. The ZIP contains the plug-in and the files for manual or Vortex installation.
