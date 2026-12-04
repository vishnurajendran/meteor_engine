// GeneratedFiles.cs
// Writes generated files only when their content changes.
//
// The generator runs whenever any engine header changes. If it rewrote every
// output each time, every file that includes one would be recompiled - for
// the binding shards that is minutes of work for a change that may not touch
// the bindings at all. Leaving unchanged files alone keeps their timestamps,
// so the build (Ninja restat) skips everything downstream of them.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace MeteorBindingGenerator;

public static class GeneratedFiles
{
    private static readonly HashSet<string> Produced = new(StringComparer.OrdinalIgnoreCase);

    public static int WrittenCount { get; private set; }
    public static int UnchangedCount { get; private set; }

    /// <summary>
    /// Writes <paramref name="content"/> to <paramref name="path"/> unless the
    /// file already holds exactly that. Returns true when the file was written.
    /// </summary>
    public static bool WriteIfChanged(string path, string content)
    {
        Produced.Add(Path.GetFullPath(path));

        if (File.Exists(path) && File.ReadAllText(path) == content)
        {
            UnchangedCount++;
            return false;
        }

        File.WriteAllText(path, content);
        WrittenCount++;
        return true;
    }

    /// <summary>
    /// Deletes binding files in <paramref name="outputDir"/> that this run did
    /// not produce - a type that lost its SCRIPT_BIND annotation, or shards
    /// beyond a lowered shard count - so stale code is never compiled.
    /// </summary>
    public static void RemoveStale(string outputDir)
    {
        if (!Directory.Exists(outputDir))
            return;

        var candidates = Directory.EnumerateFiles(outputDir, "*.binding.h")
            .Concat(Directory.EnumerateFiles(outputDir, "binding_shard_*.generated.cpp"));

        foreach (var file in candidates)
        {
            if (Produced.Contains(Path.GetFullPath(file)))
                continue;
            File.Delete(file);
            Console.WriteLine($"  Removed stale: {Path.GetFileName(file)}");
        }
    }
}
