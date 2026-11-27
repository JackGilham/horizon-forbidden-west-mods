using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32.SafeHandles;

[assembly: AssemblyTitle("Untimed Arena Medals")]
[assembly: AssemblyProduct("Untimed Arena Medals")]
[assembly: AssemblyDescription("Arena reward and HUD mod installer for Horizon Forbidden West Complete Edition")]
[assembly: AssemblyVersion("1.0.2.0")]
[assembly: AssemblyInformationalVersion("1.0.2")]

internal static class UntimedArena
{
    private const string Title = "Untimed Arena Medals";
    private const string GameName = "HorizonForbiddenWest.exe";
    private const string Original = "9CEC6626AB60059D186EDBACCA4CE667573E8B28C916FCA1E07072002055429E";
    private const string Modded = "D43FBE90AE8DED9BDA816E24C7E7A8ABB7FAD656BD19024C56226BF3B7BE2F69";

    [STAThread]
    private static int Main(string[] args)
    {
        bool interactive = args.Length == 0 || (args.Length == 2 && args[0] == "prompt");
        try
        {
            if (args.Length != 0 && args.Length != 2)
            {
                throw new ArgumentException("Use UntimedArena.exe by itself, or specify install, remove, status or prompt followed by the game folder.");
            }

            string folder = args.Length == 0 ? FindGameFolder() : Path.GetFullPath(args[1]);
            if (folder == null)
            {
                return 0;
            }
            string path = Path.Combine(folder, GameName);
            string command = interactive ? "prompt" : args[0];
            if (command != "prompt" && command != "install" && command != "remove" && command != "status")
            {
                throw new ArgumentException("Choose install, remove, status or prompt.");
            }

            if (command == "status")
            {
                Console.WriteLine(ReadGameState(path) == Original ? "Original game executable." : Title + " is installed.");
                return 0;
            }

            if (interactive)
            {
                bool installing = ReadGameState(path) == Original;
                string question = installing
                    ? "Install " + Title + "?\n\nWinning an Arena fight will qualify for its usual rewards at any finish time. The in-fight clock will be hidden."
                    : "Remove " + Title + "?\n\nThis restores the original signed game executable and its Arena rules.";
                if (installing)
                {
                    question += "\n\nWhile the mod is installed, Windows will report that the game's Sony signature is invalid.";
                }
                DialogResult answer = MessageBox.Show(question + "\n\n" + path, Title,
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
                if (answer != DialogResult.Yes)
                {
                    return 0;
                }
                command = installing ? "install" : "remove";
            }

            bool install = command == "install";
            string result = SetInstalled(path, install);
            if (interactive)
            {
                MessageBox.Show(result, Title, MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
            else
            {
                Console.WriteLine(result);
            }
            return 0;
        }
        catch (Exception ex)
        {
            if (interactive)
            {
                MessageBox.Show(ex.Message, Title, MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            else
            {
                Console.Error.WriteLine(ex.Message);
            }
            return 1;
        }
    }

    private static string FindGameFolder()
    {
        string folder = AppDomain.CurrentDomain.BaseDirectory;
        if (File.Exists(Path.Combine(folder, GameName)))
        {
            return folder;
        }

        using (OpenFileDialog selectGame = new OpenFileDialog())
        {
            selectGame.Title = "Select Horizon Forbidden West Complete Edition";
            selectGame.FileName = GameName;
            selectGame.Filter = GameName + "|" + GameName;
            selectGame.RestoreDirectory = true;
            if (selectGame.ShowDialog() != DialogResult.OK)
            {
                return null;
            }
            if (!string.Equals(Path.GetFileName(selectGame.FileName), GameName, StringComparison.OrdinalIgnoreCase))
            {
                throw new InvalidDataException("Select " + GameName + " from the game's installation folder.");
            }
            return Path.GetDirectoryName(selectGame.FileName);
        }
    }

    private static string Hash(Stream stream)
    {
        stream.Position = 0;
        using (SHA256 sha = SHA256.Create())
        {
            return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
        }
    }

    private static string HashFile(string path)
    {
        using (FileStream file = File.OpenRead(path))
        {
            return Hash(file);
        }
    }

    private static string ReadGameState(string path)
    {
        string hash = HashFile(path);
        if (hash != Original && hash != Modded)
        {
            throw new InvalidDataException("This installer supports the original Steam 1.5.80.0 executable and its " + Title + " version. This file has a different SHA-256 hash.\n\n" + path);
        }
        return hash;
    }

    private static void RequireGameClosed(string path)
    {
        Process[] games = Process.GetProcessesByName("HorizonForbiddenWest");
        try
        {
            foreach (Process game in games)
            {
                try
                {
                    using (ProcessModule module = game.MainModule)
                    {
                        if (module == null || SameFile(path, module.FileName))
                        {
                            throw new IOException("Close Horizon Forbidden West and run the installer again.");
                        }
                    }
                }
                catch (InvalidOperationException) when (game.HasExited)
                {
                    // A game that exited during the check has released its executable.
                }
            }
        }
        finally
        {
            foreach (Process game in games)
            {
                game.Dispose();
            }
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct FileId
    {
        public ulong Volume;
        public ulong Low;
        public ulong High;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetFileInformationByHandleEx(SafeFileHandle file, int informationClass,
        out FileId information, uint size);

    private static FileId ReadFileId(string path)
    {
        const int fileIdInfo = 18;
        using (FileStream stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        {
            FileId id;
            if (!GetFileInformationByHandleEx(stream.SafeFileHandle, fileIdInfo, out id, (uint)Marshal.SizeOf(typeof(FileId))))
            {
                throw new Win32Exception(Marshal.GetLastWin32Error());
            }
            return id;
        }
    }

    private static bool SameFile(string path, string runningPath)
    {
        if (string.Equals(path, runningPath, StringComparison.OrdinalIgnoreCase))
        {
            return true;
        }
        // Drive aliases, directory junctions and hard links can name the same running image.
        FileId target = ReadFileId(path);
        FileId running = ReadFileId(runningPath);
        return target.Volume == running.Volume && target.Low == running.Low && target.High == running.High;
    }

    private static string SetInstalled(string path, bool install)
    {
        string desired = install ? Modded : Original;
        string expected = install ? Original : Modded;
        bool first;
        using (Mutex gate = new Mutex(false, @"Local\UntimedArena-27351317-759D-473D-BCB7-B8A6AB32481F", out first))
        {
            if (!first)
            {
                throw new IOException("Another copy of the installer is working. Allow it to finish and try again.");
            }
            if (ReadGameState(path) == desired)
            {
                return install ? Title + " is already installed." : "The original game executable is already in place.";
            }
            RequireGameClosed(path);
            ReplaceGame(path, install, expected, desired);
        }
        return install
            ? Title + " is installed. Start the game from Steam. Open this installer again to remove the mod."
            : Title + " was removed. The restored game executable matches the original SHA-256 hash.";
    }

    private static void ReplaceGame(string path, bool install, string expected, string desired)
    {
        string prefix = Path.Combine(Path.GetDirectoryName(path), ".untimed-arena-" + Guid.NewGuid().ToString("N"));
        string staged = prefix + ".tmp";
        string previous = prefix + ".previous";
        string intervening = prefix + ".intervening";
        FileStream output = new FileStream(staged, FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None);
        try
        {
            using (output)
            using (FileStream source = File.OpenRead(path))
            {
                source.CopyTo(output);
                if (Hash(output) != expected)
                {
                    throw new IOException("The game executable changed during preparation. Close Steam updates and try again.");
                }

                // CombatArenaChallengeInstance queues the configured rewards after all three
                // guards (success, unclaimed, reward present). Skip only the elapsed-time rejection.
                output.Position = 0xE5F5CC;
                byte[] reward = install ? new byte[] { 0x90, 0x90 } : new byte[] { 0x72, 0x07 };
                output.Write(reward, 0, reward.Length);

                // Use the base challenge's untimed HUD answer in the Arena's own vtable.
                // Both preferred-base pointers occupy the same existing DIR64 relocation slot.
                output.Position = 0x190F138;
                byte[] hud = install ? new byte[] { 0xC0, 0x03, 0x05 } : new byte[] { 0xE0, 0xFA, 0x04 };
                output.Write(hud, 0, hud.Length);
                output.Flush(true);
                if (Hash(output) != desired)
                {
                    throw new InvalidDataException("The prepared executable failed its SHA-256 check.");
                }
            }

            // Keep the displaced file until both sides of the replacement have been verified.
            RequireGameClosed(path);
            ExchangeFiles(staged, path, previous);
            string displaced = HashFile(previous);
            if (HashFile(path) != desired)
            {
                throw new IOException("The game executable changed during replacement.");
            }
            if (displaced != expected)
            {
                ExchangeFiles(previous, path, intervening);
                if (HashFile(path) != displaced || HashFile(intervening) != desired)
                {
                    throw new IOException("The game executable changed again during recovery.");
                }
                File.Delete(intervening);
                throw new IOException("A different executable arrived during replacement. The installer put that file back.");
            }
            File.Delete(previous);
        }
        catch (Exception ex)
        {
            string retained = "";
            foreach (string savedPath in new string[] { previous, intervening })
            {
                if (File.Exists(savedPath))
                {
                    retained += "\n" + savedPath;
                }
            }
            if (retained.Length != 0)
            {
                throw new IOException(ex.Message + "\n\nFiles preserved for recovery" + retained, ex);
            }
            throw;
        }
        finally
        {
            File.Delete(staged);
        }
    }

    private static void ExchangeFiles(string source, string destination, string backup)
    {
        try
        {
            File.Replace(source, destination, backup);
        }
        catch (IOException)
        {
            // Windows can move the original to the backup name before reporting a failed swap.
            // Move never overwrites a file that Steam puts at the destination in the meantime.
            if (!File.Exists(destination) && File.Exists(backup))
            {
                File.Move(backup, destination);
            }
            throw;
        }
    }
}
