package dev.uscvr.rhythm;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;
import java.util.zip.*;

public final class SongFilesTest {
    static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }
    static InputStream archive(String... names) throws IOException {
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        try (ZipOutputStream zip=new ZipOutputStream(data)) {
            for (String name:names) {
                zip.putNextEntry(new ZipEntry(name));
                zip.write(("\ufefftitle=Short\nartist=Artist\nlevel=9\nt=174-220\nm=audio.ogg;fx.ogg\n"+
                           "--\n1000|00|--\n--\n").getBytes(StandardCharsets.UTF_8));
                zip.closeEntry();
            }
        }
        return new ByteArrayInputStream(data.toByteArray());
    }
    static void copiedLibrary(File parent) throws Exception {
        File root=new File(parent,"songs");
        File pack=new File(root,"songs/Pack A/Track");
        File charts=new File(pack,"Charts");
        File audio=new File(pack,"Audio/音楽.OGG");
        check(charts.mkdirs() && audio.getParentFile().mkdirs());
        Files.write(audio.toPath(),new byte[]{1});
        String source="title=夜空のかけら\r\nartist=星野ミナ\r\nt=160.5\r\nm=..\\audio\\.\\音楽.ogg;fx.ogg\r\n"+
                      "jacket=..\\JACKET.PNG\r\npo=43000\r\npl=9000\r\ntitle_translit=Night Sky\r\nlevel=12\r\ndifficulty=extended\r\n--\r\n1000|00|--\r\n--\r\n";
        File hard=new File(charts,"exh.KSH");
        Files.write(hard.toPath(),source.getBytes("windows-31j"));
        File easy=new File(charts,"nov.ksh");
        Files.writeString(easy.toPath(),"\ufeff"+source.replace("extended","light").replace("12","4"));
        Files.writeString(new File(pack,"jacket.png").toPath(),"ignored");
        Files.writeString(new File(pack,"course.kco").toPath(),"ignored");
        // Traversal and symlinks must not expose files outside this library.
        File outside=new File(parent,"private.ogg");
        Files.write(outside.toPath(),new byte[]{1});
        Files.createSymbolicLink(new File(root,"link.ogg").toPath(),outside.toPath());
        Files.createSymbolicLink(new File(root,"loop").toPath(),root.toPath());
        for (String name:new String[]{"link.ogg","../private.ogg","C:\\audio.ogg","/private.ogg","missing.ogg"})
            Files.writeString(new File(root,"bad"+name.hashCode()+".ksh").toPath(),"t=90\nm="+name+"\n--\n");
        Map<String,SongFiles.Entry> songs=new HashMap<>();
        check(new SongFiles.Index().scan(root,songs)==5 && songs.size()==2);
        SongFiles.Entry entry=songs.get(SongFiles.digest(Files.readAllBytes(hard.toPath())));
        check(entry.level==12 && entry.difficulty.equals("extended") && entry.source().equals(source));
        for (SongFiles.Entry e:songs.values()) {
            check(e.jacket().equals(new File(pack,"jacket.png")) && e.offsetMs()==43000 && e.lengthMs()==9000);
            check(e.music.equals(audio) && e.bpm==161);
            check(SongFiles.displayTitle(e.title,e.id).equals("夜空のかけら") && e.artist.equals("星野ミナ"));
        }
        check(SongFiles.displayTitle("か\u3099 / Remix",entry.id).equals("が / Remix"));
        String longTitle="星".repeat(127)+"𠮟";
        check(SongFiles.shortText(longTitle+"!").equals(longTitle));
        check(SongFiles.displayTitle("  ","0123456789").equals("Chart 01234567"));
        Romaji romaji=new Romaji(()->new GZIPInputStream(new FileInputStream("Quest/readings.tsv.gz")));
        check(romaji.aliases("東京").contains("toukyou") && romaji.aliases("東京").contains("tokyo"));
        check(romaji.aliases("ハッピー").contains("happi"));
        Set<String> favorites=new HashSet<>();
        for (SongFiles.Entry e:songs.values()) {
            check(e.folder.equals("Pack A"));
            favorites.add(e.favoriteId());
            String aliases=e.aliases(romaji);
            check(aliases.contains("yozoranokakera") && aliases.contains("hoshinomina") && aliases.contains("NightSky"));
        }
        check(favorites.size()==1);
        File cache=new File(parent,"index");
        SongFiles.Index.save(cache,songs.values());
        songs.clear();
        check(new SongFiles.Index(cache).scan(root,songs)==5 && songs.size()==2);
        for (SongFiles.Entry e:songs.values()) {
            check(e.jacket().equals(new File(pack,"jacket.png")) && e.offsetMs()==43000 && e.lengthMs()==9000);
            check(e.title.equals("夜空のかけら") && e.artist.equals("星野ミナ"));
            check(e.aliases(new Romaji(()->{throw new AssertionError();})).contains("yozora"));
        }
        check(easy.delete());
        Files.writeString(hard.toPath(),source.replace("夜空のかけら","Changed title"));
        try { entry.source(); throw new AssertionError("stale chart"); }
        catch (IOException expected) {}
        songs.clear();
        check(new SongFiles.Index(cache).scan(root,songs)==5 && songs.size()==1);
        check(songs.values().iterator().next().title.equals("Changed title"));
        SongFiles.Index.save(cache,songs.values());
        check(audio.delete());
        songs.clear();
        check(new SongFiles.Index(cache).scan(root,songs)==6 && songs.isEmpty());
    }
    static void largeLibrary(File parent) throws Exception {
        File root=new File(parent,"large");
        File deep=new File(root,"a/b/c/d/e/f/g/h/i/j/k/l/m/n");
        check(deep.mkdirs());
        Files.write(new File(deep,"music.ogg").toPath(),new byte[]{1});
        for (int i=0;i<2005;i++)
            Files.writeString(new File(deep,i+".ksh").toPath(),"title="+i+"\nt=150\nm=music.ogg\n--\n1000|00|--\n--\n");
        Map<String,SongFiles.Entry> songs=new HashMap<>();
        check(new SongFiles.Index().scan(root,songs)==0 && songs.size()==2005);
        check(songs.values().iterator().next().folder.endsWith("m / n"));
    }

    static void audioCache(File root,File music) throws IOException {
        File first=SongFiles.audioCache(root,music,out->out.write(new byte[96000]));
        check(first.equals(SongFiles.audioCache(root,music,out->{ throw new AssertionError("decoded twice"); })));
        Files.write(music.toPath(),new byte[]{1,2});
        try {
            SongFiles.audioCache(root,music,out->{
                out.write(new byte[96000]);
                throw new InterruptedIOException();
            });
            throw new AssertionError("cancelled decode published");
        } catch (InterruptedIOException expected) {}
        File replaced=SongFiles.audioCache(root,music,out->out.write(new byte[192000]));
        check(!first.equals(replaced) && replaced.length()==192000);
    }

    public static void main(String[] args) throws Exception {
        File root=Files.createTempDirectory("song-test").toFile().getCanonicalFile();
        try {
            SongFiles.extract(root,archive("pack/easy.ksh","pack/extra.KSH","pack/audio.ogg","pack/cover.JPG","ignored.exe","broken.ksh"));
            Map<String,SongFiles.Entry> songs=new HashMap<>();
            check(new SongFiles.Index().scan(root,songs)==1 && songs.size()==1);
            SongFiles.Entry entry=songs.values().iterator().next();
            check(entry.folder.equals("Imports"));
            check(entry.title.equals("Short") && entry.bpm==174 && entry.level==9 && entry.source().startsWith("title="));
            check(new File(root,"pack/cover.JPG").exists());
            check(!new File(root,"ignored.exe").exists());
            copiedLibrary(root);
            largeLibrary(root);
            for (String path:new String[]{"../escape.ksh","/outside.wav","a\\..\\b.ogg","c:/drive.mp3","pack/easy.ksh"}) {
                try { SongFiles.extract(root,archive(path)); throw new AssertionError(path); }
                catch (IOException expected) {}
            }
            try { SongFiles.read(archive("too-big.ksh"),4); throw new AssertionError(); }
            catch (IOException expected) {}
            audioCache(root,entry.music);
            ByteArrayOutputStream mono=new ByteArrayOutputStream();
            SongFiles.Mixer mixer=new SongFiles.Mixer(mono);
            for (int i=0;i<100;i++) {
                ByteBuffer block=ByteBuffer.allocate(441*4).order(ByteOrder.LITTLE_ENDIAN);
                for (int j=0;j<441;j++) block.putShort((short)300).putShort((short)-100);
                mixer.append(block.flip(),44100,2);
            }
            check(mixer.samples==47999 && mono.size()==95998);
            ByteBuffer out=ByteBuffer.wrap(mono.toByteArray()).order(ByteOrder.LITTLE_ENDIAN);
            while (out.hasRemaining()) check(out.getShort()==100);
            mono.reset();
            ByteBuffer direct=ByteBuffer.allocateDirect(40004).order(ByteOrder.LITTLE_ENDIAN);
            for (int i=0;i<10001;i++) direct.putShort((short)-32768).putShort((short)32766);
            new SongFiles.Mixer(mono).append(direct.flip(),48000,2);
            check(mono.size()==20002);
            for (byte b:mono.toByteArray()) check(b==-1);
        } finally { SongFiles.discard(root); }
        System.out.println("Song import tests passed");
    }
}
