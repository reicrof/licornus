// An import-only pixel sink for the supplied SiegeArt generator.
// The generator and its Unity textures aren't linked into the game.
using System;
using System.IO;
using GameJam.MushroomSiege;
using UnityEngine;

namespace UnityEngine {
    public struct Vector2 { public Vector2(float x, float y) {} }
    public struct Rect { public Rect(int x, int y, int w, int h) {} }
    public static class Mathf {
        public static int Min(int a,int b) => Math.Min(a,b);
        public static int Max(int a,int b) => Math.Max(a,b);
        public static float Sqrt(float x) => (float)Math.Sqrt(x);
        public static float Cos(float x) => (float)Math.Cos(x);
        public static float Atan2(float y,float x) => (float)Math.Atan2(y,x);
    }
    public struct Color {
        public byte R,G,B,A;
        public Color(float r,float g,float b,float a) {
            R=(byte)Math.Round(255*r); G=(byte)Math.Round(255*g);
            B=(byte)Math.Round(255*b); A=(byte)Math.Round(255*a);
        }
    }
    public enum TextureFormat { RGBA32 }
    public enum FilterMode { Point }
    public enum TextureWrapMode { Clamp }
    public static class Object { public static void Destroy(object resource) {} }
    public class Texture2D {
        public int Width,Height;
        public string name;
        public FilterMode filterMode;
        public TextureWrapMode wrapMode;
        public Color[] pixels;
        public Texture2D(int w,int h,TextureFormat f,bool mip) { Width=w; Height=h; }
        public void SetPixels(Color[] data) { pixels=data; }
        public void Apply() {}
    }
    public class Sprite {
        public Texture2D texture;
        public string name;
        public static Sprite Create(Texture2D data, Rect rect, Vector2 pivot, int width) =>
            new Sprite { texture=data };
    }
}
namespace GameJam.MushroomSiege {
    public static class SiegeCatalog {
        public static bool Hero(SiegeKind k) => k<=SiegeKind.Toad;
    }
}
class Atlas {
    static byte[] rgba = new byte[512*512*4];

    static void Pack(int slot, Sprite sprite, bool flip=false) {
        var t=sprite.texture;
        for(int y=0;y<32;y++) for(int x=0;x<32;x++) {
            int sx=Math.Min(t.Width-1,Math.Max(0,x-(32-t.Width)/2));
            int sy=Math.Min(t.Height-1,Math.Max(0,y-(32-t.Height)/2));
            var c=t.pixels[(t.Height-1-sy)*t.Width+(flip?t.Width-1-sx:sx)];
            int i=4*((slot/16*32+y)*512+slot%16*32+x);
            rgba[i]=c.R; rgba[i+1]=c.G; rgba[i+2]=c.B; rgba[i+3]=c.A;
        }
    }

    static void Main(string[] args) {
        using(var art=new SiegeArt()) {
            for(int i=0;i<25;i++) for(int frame=0;frame<2;frame++)
                for(int side=0;side<2;side++)
                    Pack(i*4+frame+side*2,art.Actor((SiegeKind)i,frame),side!=0);
            for(int stage=0;stage<2;stage++) for(int tile=1;tile<=10;tile++)
                Pack(100+stage*12+tile,art.Tile((SiegeTile)tile,stage!=0));
            int j=124;
            foreach(var key in new[]{"hill","cloud","bush","castle"})
                Pack(j++,art.Decoration(key));
            for(int y=256;y<288;y++)for(int x=0;x<32;x++)for(int c=0;c<4;c++)
                rgba[4*(y*512+x)+c]=255;
            File.WriteAllBytes(args[0],rgba);
        }
    }
}
