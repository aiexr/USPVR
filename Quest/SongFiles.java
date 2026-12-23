package dev.uscvr.rhythm;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.*;
import java.nio.file.*;
import java.security.*;
import java.text.Normalizer;
import java.util.*;
import java.util.zip.*;

// Shared by the document picker and USB scan. No archive paths
// are ever resolved outside the new staging directory.
final class SongFiles {
    static final int MB = 1 << 20;
    static final int MAX_CHART = 2*MB, MAX_AUDIO = 96*MB, MAX_IMAGE = 8*MB;
    static final int MAX_SECONDS = 600;

    static boolean audio(String name) {
        return name.toLowerCase(Locale.ROOT).matches(".*\\.(ogg|wav|mp3|flac|m4a|opus|aac)");
    }
    static boolean image(String name) {
        return name.toLowerCase(Locale.ROOT).matches(".*\\.(png|jpe?g|webp|bmp)");
    }
    static int limit(String name) {
        return chart(name) ? MAX_CHART : audio(name) ? MAX_AUDIO : image(name) ? MAX_IMAGE : 0;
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
                if (!e.isDirectory() && limit(name)>0 && !name.startsWith("__MACOSX/"))
                    save(stage,name,zip,Math.min(remaining,limit(name)));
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
    static String displayTitle(String title,String id) {
        String value=shortText(title).trim();
        return value.isEmpty() ? "Chart "+id.substring(0,Math.min(8,id.length())) : value;
    }
    static String shortText(String text) {
        String value=Normalizer.normalize(text,Normalizer.Form.NFC);
        int count=Math.min(128,value.codePointCount(0,value.length()));
        return value.substring(0,value.offsetByCodePoints(0,count)).replaceAll("[\\p{Cntrl}]"," ");
    }
    static String digest(byte[] bytes) {
        try {
            byte[] hash=MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder id=new StringBuilder();
            for (byte b : hash) id.append(Integer.toHexString(256+(b&255)).substring(1));
            return id.toString();
        } catch (NoSuchAlgorithmException impossible) { throw new AssertionError(impossible); }
    }

    // A chart can share audio with a sibling difficulty. Resolve Windows-style
    // paths relative to the chart, never relative to the process or outside the
    // library. ZIP extraction still uses the stricter path() rules above.
    private static File resolveFile(File root,File chart,String name,int limit) throws IOException {
        name=name.replace('\\','/');
        if (name.startsWith("/") || name.indexOf(':')>=0 || name.indexOf(0)>=0)
            throw new IOException("Invalid media path");
        File target=chart.getParentFile();
        for (String part:name.split("/")) {
            if (part.isEmpty() || part.equals(".")) continue;
            if (part.equals("..")) {
                if (target.equals(root)) throw new IOException("Media outside library");
                target=target.getParentFile();
                continue;
            }
            File next=new File(target,part);
            if (!next.exists()) {
                // Case and Unicode normalization can change on the way from PC to Quest.
                String key=Normalizer.normalize(part,Normalizer.Form.NFC);
                File[] siblings=target.listFiles();
                File match=null;
                if (siblings!=null) for (File other:siblings) {
                    if (!Normalizer.normalize(other.getName(),Normalizer.Form.NFC).equalsIgnoreCase(key)) continue;
                    if (match!=null) throw new IOException("Ambiguous media path");
                    match=other;
                }
                if (match==null) throw new IOException("Missing media");
                next=match;
            }
            if (Files.isSymbolicLink(next.toPath()) || !next.exists()) throw new IOException("Missing media");
            target=next;
        }
        target=target.getCanonicalFile();
        if (!target.toPath().startsWith(root.toPath()) || !target.isFile() ||
            target.length()>limit || target.length()==0) throw new IOException("Invalid media");
        return target;
    }

    // Cache chart metadata only. Each walk still discovers additions and removals
    // and resolves the audio again. Loading rechecks the exact chart content.
    private static final class Header {
        final String id,title,artist,track,difficulty,jacket;
        final int offsetMs,lengthMs;
        private static int milliseconds(String text,int fallback,int max) {
            try {
                int value=Integer.parseInt(text);
                return value>0 && value<=max ? value : fallback;
            } catch (NumberFormatException invalid) { return fallback; }
        }
        String aliases;
        String hints="";
        final int bpm,level;
        final long modified,size;
        Header(File file) throws IOException {
            modified=file.lastModified();
            size=file.length();
            byte[] bytes=read(new FileInputStream(file),MAX_CHART);
            id=digest(bytes);
            Map<String,String> header=new HashMap<>();
            try (BufferedReader lines=new BufferedReader(new StringReader(decode(bytes)))) {
                for (String line; (line=lines.readLine())!=null && !line.trim().equals("--");) {
                    if (line.length()>4096) throw new IOException("Invalid header");
                    int at=line.indexOf('=');
                    if (at>0) header.put(line.substring(0,at).trim(),line.substring(at+1).trim());
                }
            }
            title=header.getOrDefault("title",file.getName());
            artist=header.getOrDefault("artist","");
            StringJoiner extra=new StringJoiner("\n");
            for (String field:new String[]{"title","artist"})
                for (String suffix:new String[]{"_translit","_yomi","_reading","_romanized","_romaji"})
                    if (header.containsKey(field+suffix)) extra.add(shortText(header.get(field+suffix)));
            hints=extra.toString();
            difficulty=header.getOrDefault("difficulty","");
            level=Integer.parseInt(header.getOrDefault("level","0"));
            float tempo=Float.parseFloat(header.getOrDefault("t","").split("-",-1)[0]);
            if (!(tempo>=1 && tempo<=10000) || level<0 || level>99) throw new IOException("Invalid chart header");
            bpm=Math.round(tempo);
            jacket=header.getOrDefault("jacket","");
            offsetMs=milliseconds(header.get("po"),0,MAX_SECONDS*1000);
            lengthMs=milliseconds(header.get("pl"),10000,20000);
            track=header.getOrDefault("m","").split(";",-1)[0].trim();
        }
        Header(DataInputStream in) throws IOException {
            modified=in.readLong(); size=in.readLong();
            id=in.readUTF(); title=in.readUTF(); artist=in.readUTF(); track=in.readUTF(); difficulty=in.readUTF();
            jacket=in.readUTF(); offsetMs=in.readInt(); lengthMs=in.readInt();
            bpm=in.readInt(); level=in.readInt();
            if (in.readBoolean()) aliases=in.readUTF();
            else hints=in.readUTF();
        }
        void write(DataOutputStream out) throws IOException {
            out.writeLong(modified); out.writeLong(size);
            out.writeUTF(id); out.writeUTF(title); out.writeUTF(artist); out.writeUTF(track); out.writeUTF(difficulty);
            out.writeUTF(jacket); out.writeInt(offsetMs); out.writeInt(lengthMs);
            out.writeInt(bpm); out.writeInt(level);
            out.writeBoolean(aliases!=null);
            out.writeUTF(aliases!=null ? aliases : hints);
        }
    }

    static final class Entry {
        final File file,music,root;
        final String id,title,artist,difficulty;
        String folder;
        final int bpm,level;
        private final Header header;
        Entry(File root,File file,Header cached) throws IOException {
            this.file=file;
            this.root=root;
            header=cached!=null && cached.modified>0 && cached.modified==file.lastModified() && cached.size==file.length()
                ? cached : new Header(file);
            id=header.id; title=header.title; artist=header.artist; difficulty=header.difficulty;
            bpm=header.bpm; level=header.level;
            if (!audio(header.track)) throw new IOException("Invalid audio path");
            music=resolveFile(root,file,header.track,MAX_AUDIO);
        }
        int offsetMs() { return header.offsetMs; }
        int lengthMs() { return header.lengthMs; }
        File jacket() throws IOException {
            if (!image(header.jacket)) return null;
            return resolveFile(root,file,header.jacket,MAX_IMAGE);
        }
        void assignFolder(File root,boolean shared) {
            // Hide import hashes and copied roots. A directory containing
            // several titles is itself a pack, not a per-song wrapper.
            File leaf=file.getParentFile();
            if (!leaf.equals(root) && leaf.getName().equalsIgnoreCase("charts")) leaf=leaf.getParentFile();
            Deque<String> path=new ArrayDeque<>();
            while (!leaf.equals(root)) {
                path.addFirst(leaf.getName());
                leaf=leaf.getParentFile();
            }
            while (!path.isEmpty() && (path.peek().equalsIgnoreCase("songs") || path.peek().matches("[0-9a-f]{64}")))
                path.removeFirst();
            if (!shared && !path.isEmpty()) path.removeLast();
            folder=path.isEmpty() ? "Imports" : shortText(String.join(" / ",path));
        }
        String favoriteId() {
            String identity=artist.trim()+"\n"+title.trim();
            return digest(Normalizer.normalize(identity,Normalizer.Form.NFC).getBytes(StandardCharsets.UTF_8));
        }
        String aliases(Romaji romaji) throws IOException {
            if (header.aliases==null) {
                StringJoiner terms=new StringJoiner(" ");
                terms.add(romaji.aliases(title)).add(romaji.aliases(artist));
                if (!header.hints.isEmpty()) for (String hint:header.hints.split("\n"))
                    terms.add(hint).add(hint.replace(" ","")).add(romaji.aliases(hint));
                header.aliases=terms.toString().trim();
            }
            return header.aliases;
        }
        String source() throws IOException {
            if (!music.getCanonicalFile().equals(music) || !music.isFile() || music.length()>MAX_AUDIO ||
                !file.getCanonicalFile().equals(file) || !file.isFile()) throw new IOException("Song changed");
            byte[] data=read(new FileInputStream(file),MAX_CHART);
            if (!id.equals(digest(data))) throw new IOException("Chart changed");
            return decode(data);
        }
    }

    static final class Index {
        private final Map<String,Header> cached=new HashMap<>();
        Index() {}
        Index(File cache) {
            try (DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(cache)))) {
                int count=in.readInt();
                for (int i=0;i<count;i++) cached.put(in.readUTF(),new Header(in));
            } catch (IOException missingOrPartial) { cached.clear(); }
        }
        static void save(File cache,Collection<Entry> entries) {
            try (DataOutputStream out=new DataOutputStream(new BufferedOutputStream(new FileOutputStream(cache)))) {
                out.writeInt(entries.size());
                for (Entry e:entries) {
                    out.writeUTF(e.file.getPath());
                    e.header.write(out);
                }
            } catch (IOException unavailable) { cache.delete(); }
        }
        int scan(File folder,Map<String,Entry> result) throws IOException {
            if (!folder.exists()) return 0;
            if (Files.isSymbolicLink(folder.toPath())) return 1;
            File root=folder.getCanonicalFile();
            Deque<File> pending=new ArrayDeque<>();
            pending.push(root);
            int skipped=0;
            while (!pending.isEmpty()) {
                if (Thread.currentThread().isInterrupted()) throw new InterruptedIOException();
                File[] files=pending.pop().listFiles();
                if (files==null) { skipped++; continue; }
                List<Entry> charts=new ArrayList<>();
                for (File f:files) {
                    String name=f.getName();
                    if (name.startsWith(".") || name.equals("__MACOSX") || Files.isSymbolicLink(f.toPath())) continue;
                    if (f.isDirectory()) pending.push(f);
                    else if (chart(name) && f.isFile()) {
                        try {
                            Entry e=new Entry(root,f,cached.remove(f.getPath()));
                            charts.add(e);
                        } catch (IOException | IllegalArgumentException bad) { skipped++; }
                    }
                }
                boolean shared=charts.stream().anyMatch(e->!e.title.equals(charts.get(0).title));
                for (Entry e:charts) {
                    e.assignFolder(root,shared);
                    result.putIfAbsent(e.id,e);
                }
            }
            return skipped;
        }
    }
    static void discard(File stage) {
        File[] files=Files.isSymbolicLink(stage.toPath()) ? null : stage.listFiles();
        if (files!=null) for (File f:files) discard(f);
        stage.delete();
    }

    // The library worker is the only writer. A chart and its sibling
    // difficulties can reuse the same recording without sharing chart data.
    interface Decode { void write(OutputStream output) throws IOException; }

    static File audioCache(File root,File music,Decode decode) throws IOException {
        File dir=new File(root,"pcm-v1");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Audio cache unavailable");
        long size=music.length(), modified=music.lastModified();
        if (size<=0 || size>MAX_AUDIO) throw new IOException("Invalid audio file");
        String key=music.getPath()+"\n"+size+"\n"+modified;
        File entry=new File(dir,digest(key.getBytes(StandardCharsets.UTF_8))+".pcm");
        if (modified>0 && validPcm(entry)) {
            entry.setLastModified(System.currentTimeMillis());
            return entry;
        }
        File temp=new File(dir,"decoding.tmp");
        try {
            try (OutputStream out=new BufferedOutputStream(new FileOutputStream(temp),65536)) {
                decode.write(out);
            }
            if (!validPcm(temp) || music.length()!=size || music.lastModified()!=modified)
                throw new IOException("Incomplete or changed audio");
            Files.move(temp.toPath(),entry.toPath(),StandardCopyOption.REPLACE_EXISTING,StandardCopyOption.ATOMIC_MOVE);
        } finally { temp.delete(); }
        File[] others=dir.listFiles(f->f.getName().endsWith(".pcm") && !entry.equals(f));
        if (others!=null) {
            Arrays.sort(others,Comparator.comparingLong(File::lastModified).reversed());
            long used=entry.length();
            for (File old:others) if ((used+=old.length())>128*MB) old.delete();
        }
        return entry;
    }

    private static boolean validPcm(File file) {
        long bytes=file.length();
        return bytes>=96000 && bytes<=MAX_SECONDS*96000L && bytes%2==0;
    }

    // Convert interleaved 16-bit PCM blocks to 48 kHz mono. Keep an integer
    // clock across decoder buffers so a long chart cannot drift by a sample per block.
    static final class Mixer {
        final OutputStream out;
        final byte[] buffer=new byte[16384], input=new byte[16384];
        long frames, samples;
        int previous,rate,channels;
        Mixer(OutputStream out) { this.out=out; }
        void append(ByteBuffer pcm,int hz,int count) throws IOException {
            if (hz<8000 || hz>192000 || count<1 || count>2 ||
                (frames>0 && (rate!=hz || channels!=count))) throw new IOException("Unsupported audio format");
            rate=hz;
            channels=count;
            int used=0;
            // Bulk-copy direct codec buffers instead of crossing the buffer
            // boundary for every channel of every frame.
            int stride=count*2;
            while (pcm.remaining()>=stride) {
                int n=Math.min(input.length,pcm.remaining()/stride*stride);
                pcm.get(input,0,n);
                for (int i=0;i<n;i+=stride) {
                    int value=(input[i]&255)+(input[i+1]<<8);
                    if (count==2) value=(value+(input[i+2]&255)+(input[i+3]<<8))/2;
                    while (samples*hz<=frames*48000L) {
                        if (samples>=MAX_SECONDS*48000L) throw new IOException("Song exceeds ten minutes");
                        int sample=hz==48000 ? value : value+(int)((previous-value)*(frames*48000L-samples*hz)/48000);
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
            }
            out.write(buffer,0,used);
        }
    }
}
