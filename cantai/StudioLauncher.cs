// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Diagnostics;
using System.IO;
using System.Text.RegularExpressions;
using System.Windows.Forms;

internal static class StudioLauncher
{
    private static readonly Regex Folder = new Regex(
        @"^(?:studio-(?<v>[0-9]+\.[0-9]+\.[0-9]+)|MuseScore-Studio-Personal-(?<v>[0-9]+\.[0-9]+\.[0-9]+)-Windows-x64)$",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

    private static readonly string[] Required = {
        @"bin\MuseScoreStudio5.exe", @"bin\Qt6Core.dll", @"bin\Qt6Quick.dll",
        @"bin\platforms\qwindows.dll", @"bin\qml\QtQuick\qmldir", @"templates\categories.json"
    };

    private static bool IsLink(FileSystemInfo item)
    {
        return (item.Attributes & FileAttributes.ReparsePoint) != 0;
    }

    private static Version InstalledVersion(DirectoryInfo dir)
    {
        Match name = Folder.Match(dir.Name);
        bool legacy = dir.Name.Equals("studio-install", StringComparison.OrdinalIgnoreCase);
        if ((!name.Success && !legacy) || IsLink(dir) || IsLink(new DirectoryInfo(Path.Combine(dir.FullName, "bin"))))
            return null;

        // The bundle writes this file after the runtime. Ignore extractions in progress.
        string readme = Path.Combine(dir.FullName, "LLEGEIX-ME.md");
        if (!File.Exists(readme))
            return null;
        string number = name.Groups["v"].Value;
        if (legacy)
        {
            using (var file = File.OpenText(readme))
                number = Regex.Match(file.ReadLine() ?? "", @"\bCantai ([0-9]+\.[0-9]+\.[0-9]+)\b").Groups[1].Value;
        }
        Version version;
        if (!Version.TryParse(number, out version))
            return null;

        foreach (string relative in Required)
        {
            var file = new FileInfo(Path.Combine(dir.FullName, relative));
            if (!file.Exists || file.Length == 0 || IsLink(file))
                return null;
        }
        return version;
    }

    private static string Latest()
    {
        Version best = null;
        string executable = null;
        foreach (var dir in new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory).EnumerateDirectories())
        {
            Version version;
            try { version = InstalledVersion(dir); }
            catch (IOException) { continue; }
            catch (UnauthorizedAccessException) { continue; }
            if (version == null || (best != null && version <= best))
                continue;
            best = version;
            executable = Path.Combine(dir.FullName, Required[0]);
        }
        return executable;
    }

    // Preserve arguments such as dropped score paths, including spaces and trailing backslashes.
    private static string Quote(string arg)
    {
        return "\"" + Regex.Replace(arg, @"(\\*)(""|$)", m =>
            m.Groups[1].Value + m.Groups[1].Value + (m.Groups[2].Length == 0 ? "" : "\\\"")) + "\"";
    }

    [STAThread]
    public static int Main(string[] args)
    {
        bool check = args.Length == 1 && args[0] == "--check-launcher";
        try
        {
            string exe = Latest();
            if (exe == null)
                throw new FileNotFoundException("No s’ha trobat cap versió completa de MuseScore Studio Personal. "
                    + "Extreu el ZIP en una carpeta al costat del llançador.");
            if (check)
                Console.WriteLine(exe);
            else
                Process.Start(new ProcessStartInfo(exe, string.Join(" ", Array.ConvertAll(args, Quote))) {
                    WorkingDirectory = Path.GetDirectoryName(exe), UseShellExecute = false
                });
            return 0;
        }
        catch (Exception e)
        {
            if (check)
                Console.Error.WriteLine(e.Message);
            else
                MessageBox.Show(e.Message, "MuseScore Studio Personal", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return 1;
        }
    }
}
