using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace CapyLauncher
{
    public class Release
    {
        public string Version;
        public string Commit;
        public DateTime Date;
        public string Notes;
        public string Url;
        public string Sha256;
        public long Size;
    }

    public class Updater
    {
        const string GitHub = "https://api.github.com/repos/capyb2222/CapySR";
        const string PackageName = "CapySR-win64.zip";
        const string ManifestName = "version.json";
        const string LauncherName = "CapyLauncher.exe";
        const string BuildsName = "data/freesr-data.json";
        static readonly string[] ConfigNames = { "config/config.json", "config/hotfix.json" };

        readonly string root, api, work, stage, aside;
        readonly Dictionary<string, object> installed;

        public string Version => BuildFile.Str(installed, "version");
        public string LauncherExe => Path.Combine(root, LauncherName);

        public Updater(string root, string api = GitHub)
        {
            this.root = Path.GetFullPath(root);
            this.api = api;
            work = Path.Combine(this.root, ".update");
            stage = Path.Combine(work, "new");
            aside = Path.Combine(work, "old");
            installed = Parse(ReadText(Path.Combine(this.root, ManifestName)));
        }

        public void Clean()
        {
            if (installed == null || !Directory.Exists(work))
                return;
            try
            {
                using (Lock())
                    Directory.Delete(work, true);
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }

        public Release Check()
        {
            if (installed == null)
                return null;
            Dictionary<string, object> latest = Get(api + "/releases/latest");
            string tag = BuildFile.Str(latest, "tag_name");
            Dictionary<string, object> asset = BuildFile.List(latest, "assets").OfType<Dictionary<string, object>>()
                .FirstOrDefault(a => BuildFile.Str(a, "name") == PackageName);
            string digest = BuildFile.Str(asset, "digest");
            if (!digest.StartsWith("sha256:"))
                return null;

            Dictionary<string, object> head = Get(api + "/commits/" + Uri.EscapeDataString(tag));
            Dictionary<string, object> commit = BuildFile.Dict(head, "commit");
            string notes = BuildFile.Str(latest, "body").Trim();
            var release = new Release
            {
                Version = tag,
                Commit = BuildFile.Str(head, "sha"),
                Date = Date(BuildFile.Str(BuildFile.Dict(commit, "committer"), "date")),
                Notes = notes.Length > 0 ? notes : BuildFile.Str(commit, "message").Trim(),
                Url = BuildFile.Str(asset, "browser_download_url"),
                Sha256 = digest.Substring(7).ToLowerInvariant(),
                Size = Convert.ToInt64(asset["size"], CultureInfo.InvariantCulture),
            };
            bool newer = release.Commit != BuildFile.Str(installed, "commit") && release.Date > Date(BuildFile.Str(installed, "date"));
            return newer ? release : null;
        }

        public void Update(Release release, Action<long, long> progress, Func<bool> proceed)
        {
            using (Lock())
            {
                if (Directory.Exists(work))
                    Directory.Delete(work, true);
                Directory.CreateDirectory(stage);
                string package = Path.Combine(work, PackageName);
                Download(release, package, progress);
                if (Hash(package) != release.Sha256)
                    throw new InvalidDataException("the download is damaged");
                Extract(package);
                if (!proceed())
                    throw new InvalidOperationException("the server was started");
                Install(release);
            }
        }

        FileStream Lock() =>
            new FileStream(Path.Combine(root, ".update.lock"), FileMode.Create, FileAccess.ReadWrite, FileShare.None, 1, FileOptions.DeleteOnClose);

        void Extract(string package)
        {
            using (ZipArchive zip = ZipFile.OpenRead(package))
            {
                foreach (ZipArchiveEntry entry in zip.Entries)
                {
                    string name = entry.FullName.Replace('\\', '/');
                    if (name.EndsWith("/"))
                        continue;
                    string target = Path.GetFullPath(Under(stage, name));
                    if (!target.StartsWith(stage + "\\", StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("the download has a file outside its folder");
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    entry.ExtractToFile(target);
                }
            }
            foreach (string name in new[] { LauncherName, "capysr.exe", ConfigNames[0] })
            {
                if (!File.Exists(Under(stage, name)))
                    throw new InvalidDataException("the download has no " + name);
            }
        }

        void Install(Release release)
        {
            Dictionary<string, object> before = BuildFile.Dict(installed, "files");
            Dictionary<string, object> manifest = Describe(release);
            Dictionary<string, object> after = BuildFile.Dict(manifest, "files");
            Dictionary<string, object> defaults = BuildFile.Dict(installed, "defaults");
            var replace = new List<string>();
            var remove = new List<string>();
            var changed = new List<string>();

            foreach (string name in after.Keys)
            {
                string current = Under(root, name);
                if (!File.Exists(current))
                {
                    replace.Add(name);
                    continue;
                }
                string hash = Hash(current);
                if (hash == BuildFile.Str(after, name))
                    continue;
                bool edited = hash != BuildFile.Str(before, name);
                if (edited && (name == BuildsName || BuildFile.Str(after, name) == BuildFile.Str(before, name)))
                    continue;
                if (edited)
                    changed.Add(name);
                if (edited && ConfigNames.Contains(name))
                    MergeConfig(name, BuildFile.Str(defaults, name));
                replace.Add(name);
            }
            foreach (string name in before.Keys.Where(n => !after.ContainsKey(n)))
            {
                string current = Under(root, name);
                if (File.Exists(current) && Hash(current) == BuildFile.Str(before, name))
                    remove.Add(name);
            }

            File.WriteAllText(Under(stage, ManifestName), BuildFile.Json(manifest), new UTF8Encoding(false));
            Swap(replace.OrderBy(n => n == LauncherName).Concat(new[] { ManifestName }).ToList(), remove);
            KeepEdited(changed);
        }

        void Swap(List<string> replace, List<string> remove)
        {
            var undo = new Stack<Action>();
            try
            {
                foreach (string name in remove.Concat(replace))
                {
                    string current = Under(root, name), old = Under(aside, name);
                    if (File.Exists(current))
                    {
                        Move(current, old);
                        undo.Push(() => Move(old, current));
                    }
                    if (!replace.Contains(name))
                        continue;
                    string fresh = Under(stage, name);
                    Move(fresh, current);
                    undo.Push(() => Move(current, fresh));
                }
            }
            catch (Exception)
            {
                while (undo.Count > 0)
                    undo.Pop()();
                throw;
            }
        }

        void KeepEdited(List<string> names)
        {
            string folder = Path.Combine(root, "backup", DateTime.Now.ToString("yyyy-MM-dd HH.mm.ss", CultureInfo.InvariantCulture));
            foreach (string name in names)
            {
                try
                {
                    Move(Under(aside, name), Under(folder, name));
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
        }

        Dictionary<string, object> Describe(Release release)
        {
            var files = new Dictionary<string, object>();
            foreach (string path in Directory.GetFiles(stage, "*", SearchOption.AllDirectories))
            {
                string name = path.Substring(stage.Length + 1).Replace('\\', '/');
                if (name != ManifestName)
                    files[name] = Hash(path);
            }
            return new Dictionary<string, object>
            {
                ["version"] = release.Version,
                ["commit"] = release.Commit,
                ["date"] = release.Date.ToString("yyyy-MM-ddTHH:mm:ssZ", CultureInfo.InvariantCulture),
                ["files"] = files,
                ["defaults"] = ConfigNames.Where(files.ContainsKey).ToDictionary(n => n, n => (object)ReadText(Under(stage, n))),
            };
        }

        void MergeConfig(string name, string shipped)
        {
            Dictionary<string, object> mine = Parse(ReadText(Under(root, name)));
            Dictionary<string, object> fresh = Parse(ReadText(Under(stage, name)));
            if (mine == null || fresh == null)
                return;
            Dictionary<string, object> merged = Merge(Parse(shipped) ?? new Dictionary<string, object>(), mine, fresh);
            File.WriteAllText(Under(stage, name), BuildFile.Json(merged), new UTF8Encoding(false));
        }

        public static Dictionary<string, object> Merge(Dictionary<string, object> shipped, Dictionary<string, object> mine, Dictionary<string, object> fresh)
        {
            var merged = new Dictionary<string, object>(fresh);
            foreach (KeyValuePair<string, object> pair in mine)
            {
                bool known = shipped.TryGetValue(pair.Key, out object was);
                if (!fresh.TryGetValue(pair.Key, out object now))
                {
                    if (!known)
                        merged[pair.Key] = pair.Value;
                    continue;
                }
                if (pair.Value is Dictionary<string, object> mineInner && now is Dictionary<string, object> freshInner)
                    merged[pair.Key] = Merge(was as Dictionary<string, object> ?? new Dictionary<string, object>(), mineInner, freshInner);
                else if (known && !Same(pair.Value, was))
                    merged[pair.Key] = IsList(pair.Value) && IsList(was) && IsList(now) ? MergeList(was, pair.Value, now) : pair.Value;
            }
            return merged;
        }

        static object MergeList(object shipped, object mine, object fresh)
        {
            List<object> was = Items(shipped), have = Items(mine), now = Items(fresh);
            IEnumerable<object> added = now.Where(x => !was.Any(y => Same(x, y)) && !have.Any(y => Same(x, y)));
            IEnumerable<object> kept = have.Where(x => now.Any(y => Same(x, y)) || !was.Any(y => Same(x, y)));
            return added.Concat(kept).ToList();
        }

        static bool IsList(object value) => value is IEnumerable && !(value is string) && !(value is IDictionary);

        static List<object> Items(object value) => ((IEnumerable)value).Cast<object>().ToList();

        static bool Same(object a, object b) => BuildFile.Json(a) == BuildFile.Json(b);

        static string Under(string folder, string name) => Path.Combine(folder, name.Replace('/', '\\'));

        static void Move(string from, string to)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(to));
            File.Move(from, to);
        }

        static string Hash(string path)
        {
            using (var sha = SHA256.Create())
            using (FileStream stream = File.OpenRead(path))
                return string.Concat(sha.ComputeHash(stream).Select(b => b.ToString("x2")));
        }

        static DateTime Date(string text) =>
            DateTime.Parse(text, CultureInfo.InvariantCulture, DateTimeStyles.AdjustToUniversal | DateTimeStyles.AssumeUniversal);

        static string ReadText(string path) => File.Exists(path) ? File.ReadAllText(path) : "";

        static Dictionary<string, object> Parse(string text)
        {
            try
            {
                return new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(text) as Dictionary<string, object>;
            }
            catch (ArgumentException)
            {
                return null;
            }
        }

        static HttpWebResponse Open(string url)
        {
            var request = (HttpWebRequest)WebRequest.Create(url);
            request.UserAgent = "CapyLauncher";
            request.Timeout = 10000;
            request.ReadWriteTimeout = 20000;
            return (HttpWebResponse)request.GetResponse();
        }

        static Dictionary<string, object> Get(string url)
        {
            using (HttpWebResponse response = Open(url))
            using (var reader = new StreamReader(response.GetResponseStream()))
                return Parse(reader.ReadToEnd()) ?? throw new InvalidDataException("GitHub sent an unreadable answer");
        }

        static void Download(Release release, string target, Action<long, long> progress)
        {
            using (HttpWebResponse response = Open(release.Url))
            using (Stream source = response.GetResponseStream())
            using (FileStream file = File.Create(target))
            {
                var buffer = new byte[81920];
                long done = 0;
                int read;
                while ((read = source.Read(buffer, 0, buffer.Length)) > 0)
                {
                    done += read;
                    if (done > release.Size)
                        throw new InvalidDataException("the download is larger than it should be");
                    file.Write(buffer, 0, read);
                    progress(done, release.Size);
                }
            }
        }
    }
}
