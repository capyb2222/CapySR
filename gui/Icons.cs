using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;

namespace CapyLauncher
{
    public static class Icons
    {
        const string Source = "https://raw.githubusercontent.com/Mar-7th/StarRailRes/master/";
        static readonly string Folder = System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CapySR", "icons");
        static readonly ConcurrentDictionary<string, ImageSource> Loaded = new ConcurrentDictionary<string, ImageSource>();
        static readonly ConcurrentDictionary<string, Task<ImageSource>> Pending = new ConcurrentDictionary<string, Task<ImageSource>>();
        static readonly ConcurrentDictionary<string, bool> Missing = new ConcurrentDictionary<string, bool>();
        static readonly SemaphoreSlim Gate = new SemaphoreSlim(6);

        static readonly Dictionary<string, string> Properties = new Dictionary<string, string>
        {
            { "HPDelta", "IconMaxHP" }, { "HPAddedRatio", "IconMaxHP" }, { "AttackDelta", "IconAttack" }, { "AttackAddedRatio", "IconAttack" },
            { "DefenceDelta", "IconDefence" }, { "DefenceAddedRatio", "IconDefence" }, { "SpeedDelta", "IconSpeed" }, { "SpeedAddedRatio", "IconSpeed" },
            { "CriticalChanceBase", "IconCriticalChance" }, { "CriticalDamageBase", "IconCriticalDamage" },
            { "BreakDamageAddedRatioBase", "IconBreakUp" }, { "HealRatioBase", "IconHealRatio" }, { "SPRatioBase", "IconEnergyRecovery" },
            { "StatusProbabilityBase", "IconStatusProbability" }, { "StatusResistanceBase", "IconStatusResistance" },
            { "PhysicalAddedRatio", "IconPhysicalAddedRatio" }, { "FireAddedRatio", "IconFireAddedRatio" }, { "IceAddedRatio", "IconIceAddedRatio" },
            { "ThunderAddedRatio", "IconThunderAddedRatio" }, { "WindAddedRatio", "IconWindAddedRatio" }, { "QuantumAddedRatio", "IconQuantumAddedRatio" },
            { "ImaginaryAddedRatio", "IconImaginaryAddedRatio" }, { "ElationDamageAddedRatioBase", "IconJoy" },
        };

        static readonly Dictionary<string, string> ElementProps = new Dictionary<string, string>
        {
            { "Physical", "PhysicalAddedRatio" }, { "Fire", "FireAddedRatio" }, { "Ice", "IceAddedRatio" }, { "Lightning", "ThunderAddedRatio" },
            { "Wind", "WindAddedRatio" }, { "Quantum", "QuantumAddedRatio" }, { "Imaginary", "ImaginaryAddedRatio" },
        };

        public static string Character(int id) => "icon/character/" + id + ".png";
        public static string Lightcone(int id) => "icon/light_cone/" + id + ".png";
        public static string RelicSet(int id) => "icon/relic/" + id + ".png";
        public static string RelicPiece(int set, int slot) => "icon/relic/" + set + "_" + (slot <= 4 ? slot - 1 : slot - 5) + ".png";
        public static string Element(string element) => "icon/element/" + (element == "Lightning" ? "Thunder" : element) + ".png";
        public static string Path(string path) => "icon/path/" + (path == "The Hunt" ? "Hunt" : path) + ".png";

        public static string Property(string prop) => prop != null && Properties.TryGetValue(prop, out string icon) ? "icon/property/" + icon + ".png" : null;

        public static string ElementDamage(string element) => ElementProps.TryGetValue(element ?? "", out string prop) ? Property(prop) : null;

        public static string Skill(int avatarId, Anchor anchor)
        {
            switch (anchor.Number)
            {
                case 1: return "icon/skill/" + avatarId + "_basic_atk.png";
                case 2: return "icon/skill/" + avatarId + "_skill.png";
                case 3: return "icon/skill/" + avatarId + "_ultimate.png";
                case 4: return "icon/skill/" + avatarId + "_talent.png";
                case 5: return "icon/skill/" + avatarId + "_technique.png";
                case 6: case 7: case 8: return "icon/skill/" + avatarId + "_skilltree" + (anchor.Number - 5) + ".png";
                default: return anchor.Stats.Count > 0 ? Property(anchor.Stats[0].Prop) : null;
            }
        }

        public static Task<ImageSource> Get(string relative)
        {
            if (string.IsNullOrEmpty(relative) || Missing.ContainsKey(relative))
                return Task.FromResult<ImageSource>(null);
            if (Loaded.TryGetValue(relative, out ImageSource ready))
                return Task.FromResult(ready);
            return Pending.GetOrAdd(relative, key => Task.Run(() => Fetch(key)));
        }

        static async Task<ImageSource> Fetch(string relative)
        {
            string file = System.IO.Path.Combine(Folder, relative.Replace('/', '\\'));
            string missing = file + ".missing";
            try
            {
                if (File.Exists(missing) && (DateTime.UtcNow - File.GetLastWriteTimeUtc(missing)).TotalDays < 7)
                {
                    Missing[relative] = true;
                    return null;
                }
                if (!File.Exists(file))
                {
                    await Gate.WaitAsync();
                    try
                    {
                        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(file));
                        var request = (HttpWebRequest)WebRequest.Create(Source + relative);
                        request.Timeout = 15000;
                        using (var response = (HttpWebResponse)await request.GetResponseAsync())
                        using (var body = response.GetResponseStream())
                        using (var output = File.Create(file + ".part"))
                            await body.CopyToAsync(output);
                        File.Move(file + ".part", file);
                    }
                    catch (WebException error) when ((error.Response as HttpWebResponse)?.StatusCode == HttpStatusCode.NotFound)
                    {
                        File.WriteAllText(missing, "");
                        Missing[relative] = true;
                        return null;
                    }
                    finally
                    {
                        Gate.Release();
                    }
                }
                var image = new BitmapImage();
                image.BeginInit();
                image.CacheOption = BitmapCacheOption.OnLoad;
                image.UriSource = new Uri(file);
                image.EndInit();
                image.Freeze();
                Loaded[relative] = image;
                return image;
            }
            catch (Exception)
            {
                try { File.Delete(file + ".part"); } catch (Exception) { }
                return null;
            }
            finally
            {
                Pending.TryRemove(relative, out _);
            }
        }

        public static FrameworkElement View(string relative, double size, UIElement fallback = null, double radius = 0)
        {
            var host = new Grid { Width = size, Height = size };
            if (fallback != null)
                host.Children.Add(fallback);
            var image = new Image { Width = size, Height = size, Stretch = Stretch.Uniform, Opacity = 0 };
            RenderOptions.SetBitmapScalingMode(image, BitmapScalingMode.HighQuality);
            if (radius > 0)
                image.Clip = new RectangleGeometry(new Rect(0, 0, size, size), radius, radius);
            host.Children.Add(image);
            Fill(image, relative, fallback);
            return host;
        }

        public static async void Fill(Image image, string relative, UIElement fallback = null)
        {
            ImageSource source = await Get(relative);
            if (source == null)
                return;
            image.Source = source;
            image.BeginAnimation(UIElement.OpacityProperty, new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(220)));
            if (fallback != null)
                fallback.BeginAnimation(UIElement.OpacityProperty, new DoubleAnimation(0, TimeSpan.FromMilliseconds(220)));
        }
    }
}
