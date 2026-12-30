using System.IO;

namespace UnityEngine {
    public sealed class AudioClip {
        private int rate;
        private float[] samples;
        public static AudioClip Create(string name, int count, int channels, int rate, bool streaming) {
            if (channels != 1 || streaming) throw new InvalidDataException();
            return new AudioClip { rate = rate };
        }
        public void SetData(float[] data, int offset) { samples = data; }
        public void Save(string path, float gain) {
            using (var sink = new BinaryWriter(File.Create(path + "." + rate + ".raw")))
                foreach (float s in samples) sink.Write(s * gain);
        }
    }
}
