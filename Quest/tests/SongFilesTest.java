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
    public static void main(String[] args) throws Exception {
        File root=Files.createTempDirectory("song-test").toFile().getCanonicalFile();
        try {
            SongFiles.extract(root,archive("pack/easy.ksh","pack/extra.KSH","pack/audio.ogg","ignored.exe","broken.ksh"));
            Map<String,SongFiles.Entry> songs=new HashMap<>();
            check(SongFiles.scan(root,songs,0)==1 && songs.size()==1);
            SongFiles.Entry entry=songs.values().iterator().next();
            check(entry.title.equals("Short") && entry.bpm==174 && entry.level==9 && entry.source().startsWith("title="));
            check(!new File(root,"ignored.exe").exists());
            for (String path:new String[]{"../escape.ksh","/outside.wav","a\\..\\b.ogg","c:/drive.mp3","pack/easy.ksh"}) {
                try { SongFiles.extract(root,archive(path)); throw new AssertionError(path); }
                catch (IOException expected) {}
            }
            try { SongFiles.read(archive("too-big.ksh"),4); throw new AssertionError(); }
            catch (IOException expected) {}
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
        } finally { SongFiles.discard(root); }
        System.out.println("Song import tests passed");
    }
}
