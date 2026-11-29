using System.IO;
using System.Text;

namespace GuerrillaBuilder;

/// <summary>
/// Checks every interface script the build put in overrides\ (the .lua files the game loads with their documents)
/// against Lua 5.1's limit on a function's locals, which holds for a script's main chunk too: past 200 the script
/// doesn't load ("main function has more than 200 local variables"), its document's init is never defined, and the
/// HUD breaks (2026-11-28: rfg_ui_hud.lua at 201). Each <c>local function f</c> counts one, each name of
/// <c>local a, b = ...</c> one; a block's own locals (in a function, if, do, for, while or repeat) end with it and
/// aren't counted. Fails at more than 200; warns from 180, to leave room.
/// </summary>
static class ScriptCheck
{
    public const int LocalsLimit = 200;  // Lua 5.1's LUAI_MAXVARS
    public const int LocalsWarning = 180;

    /// <summary>Counts each script's main-chunk locals; logs the busiest and any past the limits. False if one is past 200.</summary>
    public static bool Run(Setup setup, BuildLog log)
    {
        if (!Directory.Exists(setup.Overrides)) return true;
        var counts = Directory.EnumerateFiles(setup.Overrides, "*.lua", SearchOption.AllDirectories)
            .Select(f => (File: f, Locals: MainChunkLocals(Encoding.Latin1.GetString(File.ReadAllBytes(f)))))
            .OrderByDescending(c => c.Locals).ToList();
        if (counts.Count == 0) return true;
        bool fits = true;
        foreach (var (file, locals) in counts.Where(c => c.Locals > LocalsWarning))
        {
            bool over = locals > LocalsLimit;
            fits &= !over;
            log.Line($"Script check: {Path.GetFileName(file)} has {locals} locals in its main chunk, " +
                     (over ? $"more than Lua's {LocalsLimit}: the game won't load it (group some into tables)"
                           : $"near Lua's {LocalsLimit} (group some into tables before adding more)"));
        }
        var busiest = counts[0];
        log.Line($"Script check: {counts.Count} interface scripts, the busiest {Path.GetFileName(busiest.File)} with {busiest.Locals} of " +
                 $"Lua's {LocalsLimit} locals in its main chunk" + (fits ? "" : "; some are past it (above)"));
        return fits;
    }

    /// <summary>How many locals a Lua script declares at its top level (see the class).</summary>
    public static int MainChunkLocals(string script)
    {
        var words = Words(script).ToList();
        int count = 0, depth = 0;
        for (int k = 0; k < words.Count; k++)
        {
            string w = words[k];
            if (w is "function" or "do" or "if" or "repeat") depth++;
            else if (w is "end" or "until") depth--;
            else if (w == "local" && depth == 0)
            {
                if (k + 1 < words.Count && words[k + 1] == "function")
                {
                    count++;
                    k += 2;  // past the name: its body is a block of its own
                    depth++;
                }
                else
                    while (k + 1 < words.Count && IsName(words[k + 1]))
                    {
                        count++;
                        k++;
                        if (k + 1 < words.Count && words[k + 1] == ",") k++;
                        else break;
                    }
            }
        }
        return count;
    }

    static bool IsName(string word) => word.Length > 0 && (char.IsLetter(word[0]) || word[0] == '_');

    /// <summary>The script's words and symbols, without its comments and strings (each string one "\"" word).</summary>
    static IEnumerable<string> Words(string text)
    {
        int i = 0, n = text.Length;
        while (i < n)
        {
            char c = text[i];
            if (char.IsWhiteSpace(c)) i++;
            else if (c == '-' && i + 1 < n && text[i + 1] == '-')
            {
                int level = LongBracket(text, i + 2);
                if (level >= 0) i = AfterLongBracket(text, i + 2, level);
                else
                {
                    int end = text.IndexOf('\n', i);
                    i = end < 0 ? n : end + 1;
                }
            }
            else if (c is '"' or '\'')
            {
                int j = i + 1;
                while (j < n && text[j] != c) j += text[j] == '\\' ? 2 : 1;
                i = j + 1;
                yield return "\"";
            }
            else if (c == '[' && LongBracket(text, i) is var level and >= 0)
            {
                i = AfterLongBracket(text, i, level);
                yield return "\"";
            }
            else if (char.IsLetter(c) || c == '_')
            {
                int j = i + 1;
                while (j < n && (char.IsLetterOrDigit(text[j]) || text[j] == '_')) j++;
                yield return text[i..j];
                i = j;
            }
            else
            {
                yield return c.ToString();
                i++;
            }
        }
    }

    /// <summary>The level of a long bracket ([[ is 0, [=[ is 1, ...) starting at <paramref name="at"/>, or -1 if none.</summary>
    static int LongBracket(string text, int at)
    {
        if (at >= text.Length || text[at] != '[') return -1;
        int j = at + 1;
        while (j < text.Length && text[j] == '=') j++;
        return j < text.Length && text[j] == '[' ? j - at - 1 : -1;
    }

    static int AfterLongBracket(string text, int at, int level)
    {
        string close = "]" + new string('=', level) + "]";
        int end = text.IndexOf(close, at + level + 2, StringComparison.Ordinal);
        return end < 0 ? text.Length : end + close.Length;
    }
}
