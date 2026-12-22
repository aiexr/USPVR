package dev.uscvr.rhythm;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.*;
import java.nio.file.*;
import java.security.*;
import java.util.*;
import java.util.zip.*;

// Shared by the document picker and USB scan. No archive paths
// are ever resolved outside the new staging directory.
final class SongFiles {
    static final int MB = 1 << 20;
    static final int MAX_CHART = 2*MB, MAX_AUDIO = 96*MB;
    static final int MAX_SECONDS = 600;

    static boolean audio(String name) {
        return name.toLowerCase(Locale.ROOT).matches(".*\\.(ogg|wav|mp3|flac|m4a|opus|aac)");
    }
    static boolean chart(String name) {
        return name.toLowerCase(Locale.ROOT).endsWith(".ksh");
    }
    static void copy(InputStream in, OutputStream out, int limit) throws IOException {
        byte[] buffer = new byte[32768];
        for (int n; (n=in.read(buffer))!=-1;) {
            if (n>limit) throw new IOException("File too large");
            limit-=n;
            out.write(buffer,0,n);
        }
    }
    static byte[] read(InputStream input, int limit) throws IOException {
        try (InputStream in=input; ByteArrayOutputStream out=new ByteArrayOutputStream()) {
            copy(in,out,limit);
            return out.toByteArray();
        }
    }
    static String path(String name) throws IOException {
        String result = name.replace('\\','/');
        if (result.length()>512 || result.indexOf(':')>=0 || result.indexOf(0)>=0 ||
            result.split("/").length>12) throw new IOException("Invalid path");
        for (String part : result.split("/",-1))
            if (part.isEmpty() || part.equals(".") || part.equals("..")) throw new IOException("Invalid path");
        return result;
    }
    static void save(File stage,String name,InputStream in,int limit) throws IOException {
        File file = new File(stage,path(name));
        file.getParentFile().mkdirs();
        try (OutputStream out=Files.newOutputStream(file.toPath(),StandardOpenOption.CREATE_NEW)) {
            copy(in,out,limit);
        }
    }
    static void extract(File stage,InputStream input) throws IOException {
        int entries=0, remaining=192*MB;
        try (ZipInputStream zip=new ZipInputStream(input)) {
            for (ZipEntry e; (e=zip.getNextEntry())!=null;) {
                if (++entries>512) throw new IOException("Too many files");
                String name=e.getName();
                if (!e.isDirectory() && (chart(name)||audio(name)) && !name.startsWith("__MACOSX/"))
                    save(stage,name,zip,Math.min(remaining,chart(name) ? MAX_CHART : MAX_AUDIO));
                else copy(zip,DISCARD,remaining);
                zip.closeEntry();
                if (e.getSize()<0 || e.getSize()>remaining) throw new IOException("Archive too large");
                remaining-=(int)e.getSize();
            }
        }
    }
    private static final OutputStream DISCARD=new OutputStream() {
        public void write(int b) {}
        public void write(byte[] b,int start,int count) {}
    };

    static String decode(byte[] bytes) throws IOException {
        try {
            return StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes)).toString().replaceFirst("^\\uFEFF","");
        } catch (CharacterCodingException legacy) {
            return Charset.forName("windows-31j").newDecoder().decode(ByteBuffer.wrap(bytes)).toString();
        }
    }
    static String digest(byte[] bytes) {
        try {
            byte[] hash=MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder id=new StringBuilder();
            for (byte b : hash) id.append(Integer.toHexString(256+(b&255)).substring(1));
            return id.toString();
        } catch (NoSuchAlgorithmException impossible) { throw new AssertionError(impossible); }
    }

    static final class Entry {
        final File file,music;
        final String id,title,artist;
        final int bpm,level;
        Entry(File file) throws IOException {
            this.file=file;
            byte[] bytes=read(new FileInputStream(file),MAX_CHART);
            id=digest(bytes);
            Map<String,String> header=new HashMap<>();
            try (BufferedReader lines=new BufferedReader(new StringReader(decode(bytes)))) {
                for (String line; (line=lines.readLine())!=null && !line.trim().equals("--");) {
                    int at=line.indexOf('=');
                    if (at>0) header.put(line.substring(0,at).trim(),line.substring(at+1).trim());
                }
            }
            title=header.getOrDefault("title",file.getName());
            artist=header.getOrDefault("artist","");
            level=Integer.parseInt(header.getOrDefault("level","0"));
            float tempo=Float.parseFloat(header.getOrDefault("t","").split("-",-1)[0]);
            if (!(tempo>=1 && tempo<=10000) || level<0 || level>99) throw new IOException("Invalid chart header");
            bpm=Math.round(tempo);
            String name=header.getOrDefault("m","").split(";",-1)[0].trim();
            if (name.startsWith("./")) name=name.substring(2);
            if (!audio(name)) throw new IOException("Missing audio");
            File target=new File(file.getParentFile().getCanonicalFile(),path(name));
            if (!target.exists() && target.getParentFile().equals(file.getParentFile())) {
                File[] siblings=file.getParentFile().listFiles();
                if (siblings!=null) for (File other:siblings)
                    if (other.getName().equalsIgnoreCase(name)) { target=other; break; }
            }
            if (!target.getCanonicalFile().equals(target.getAbsoluteFile()) || !target.isFile() ||
                target.length()>MAX_AUDIO || target.length()==0) throw new IOException("Invalid audio");
            music=target;
        }
        String source() throws IOException {
            if (!music.getCanonicalFile().equals(music) || !music.isFile() || music.length()>MAX_AUDIO ||
                Files.isSymbolicLink(file.toPath())) throw new IOException("Song changed");
            byte[] data=read(new FileInputStream(file),MAX_CHART);
            if (!id.equals(digest(data))) throw new IOException("Chart changed");
            return decode(data);
        }
    }
    static int scan(File folder,Map<String,Entry> result,int depth) {
        if (depth>12 || result.size()>=2000) return 0;
        File[] files=folder.listFiles();
        if (files==null) return 0;
        int skipped=0;
        for (File f : files) {
            if (result.size()>=2000) break;
            if (f.getName().startsWith(".") || Files.isSymbolicLink(f.toPath())) continue;
            if (f.isDirectory()) skipped+=scan(f,result,depth+1);
            else if (chart(f.getName()) && f.isFile()) {
                try {
                    Entry e=new Entry(f);
                    result.putIfAbsent(e.id,e);
                } catch (IOException | IllegalArgumentException bad) { skipped++; }
            }
        }
        return skipped;
    }
    static void discard(File stage) {
        File[] files=stage.listFiles();
        if (files!=null) for (File f:files) discard(f);
        stage.delete();
    }

    // Convert interleaved 16-bit PCM blocks to 48 kHz mono. Keep an integer
    // clock across decoder buffers so a long chart cannot drift by a sample per block.
    static final class Mixer {
        final OutputStream out;
        final byte[] buffer=new byte[16384];
        long frames, samples;
        int previous,rate,channels;
        Mixer(OutputStream out) { this.out=out; }
        void append(ByteBuffer pcm,int hz,int count) throws IOException {
            if (hz<8000 || hz>192000 || count<1 || count>2 ||
                (frames>0 && (rate!=hz || channels!=count))) throw new IOException("Unsupported audio format");
            rate=hz;
            channels=count;
            pcm.order(java.nio.ByteOrder.LITTLE_ENDIAN);
            int used=0;
            while (pcm.remaining()>=2*count) {
                int value=pcm.getShort();
                if (count==2) value=(value+pcm.getShort())/2;
                while (samples*hz<=frames*48000L) {
                    if (samples>=MAX_SECONDS*48000L) throw new IOException("Song exceeds ten minutes");
                    int sample=value+(int)((previous-value)*(frames*48000L-samples*hz)/48000);
                    buffer[used++]=(byte)sample;
                    buffer[used++]=(byte)(sample>>8);
                    if (used==buffer.length) {
                        out.write(buffer);
                        used=0;
                    }
                    samples++;
                }
                previous=value;
                frames++;
            }
            out.write(buffer,0,used);
        }
    }
}
