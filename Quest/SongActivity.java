package dev.uscvr.rhythm;

import android.app.NativeActivity;
import android.content.*;
import android.database.Cursor;
import android.media.*;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;
import java.util.concurrent.*;
import org.json.*;

// Only explicitly requested files leave the system picker. Archive handling,
// indexing and audio decoding all run off the XR and audio threads.
public final class SongActivity extends NativeActivity {
    private static final int PICK=41;
    private AudioFocusRequest focus;
    private boolean hasFocus;

    private void requestGameAudio() {
        AudioManager manager=getSystemService(AudioManager.class);
        if (focus==null) {
            focus=new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setOnAudioFocusChangeListener(change -> {
                    hasFocus=change==AudioManager.AUDIOFOCUS_GAIN;
                    android.util.Log.i("USP-VR","Audio focus change "+change);
                }).build();
        }
        if (!hasFocus) {
            hasFocus=manager.requestAudioFocus(focus)==AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
            android.util.Log.i("USP-VR","Game audio focus granted "+hasFocus);
        }
    }
    @Override protected void onResume() {
        super.onResume();
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        requestGameAudio();
    }
    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) requestGameAudio();
    }
    @Override protected void onPause() {
        if (focus!=null) getSystemService(AudioManager.class).abandonAudioFocusRequest(focus);
        hasFocus=false;
        super.onPause();
    }

    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final Map<String,SongFiles.Entry> local=new LinkedHashMap<>();
    private volatile byte[] response,radarSource;
    // Preview reads share the library worker, but never replace a load or
    // scan response if the player selects a chart while the read is pending.
    public byte[] pollRadar() {
        byte[] result=radarSource;
        if (result!=null) radarSource=null;
        return result;
    }

    public byte[] pollSongs() {
        byte[] result=response;
        if (result!=null) response=null;
        return result;
    }
    private void reply(JSONObject json) {
        response=json.toString().getBytes(StandardCharsets.UTF_8);
    }
    private void error(String text) {
        try { reply(new JSONObject().put("error",text)); }
        catch (JSONException impossible) { throw new AssertionError(impossible); }
    }

    public void requestSongs(String op,String arg) {
        if (op.equals("radar")) {
            worker.execute(() -> {
                try {
                    SongFiles.Entry entry=local.get(arg);
                    radarSource=entry==null ? new byte[0] : entry.source().getBytes(StandardCharsets.UTF_8);
                } catch (IOException invalid) { radarSource=new byte[0]; }
            });
        } else if (op.equals("pick")) {
            runOnUiThread(() -> {
                try {
                    startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                        .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                        .putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true),PICK);
                } catch (RuntimeException unavailable) { error("No file picker. Use USB and Scan folder."); }
            });
        } else worker.execute(() -> serve(op,arg,null));
    }
    @Override protected void onActivityResult(int code,int result,Intent data) {
        super.onActivityResult(code,result,data);
        if (code!=PICK) return;
        if (result!=RESULT_OK || data==null) { error("Import cancelled"); return; }
        worker.execute(() -> serve("pick","",data));
    }
    @Override protected void onDestroy() {
        worker.shutdownNow();
        super.onDestroy();
    }
    private void serve(String op,String arg,Intent data) {
        try {
            switch (op) {
            case "load": load(local.get(arg)); break;
            case "scan": scan(arg.equals("startup")); break;
            case "pick": install(data); break;
            default: error("Unknown song request");
            }
        } catch (Exception failure) {
            if (op.equals("load")) error("Cannot decode this chart or audio");
            else if (op.equals("scan")) error("Cannot read songs folder");
            else error("Choose a ZIP or matching KSH and audio files");
        }
    }
    private void scan(boolean useCache) throws Exception {
        File cache=new File(getCacheDir(),"song-index-v1");
        SongFiles.Index index=useCache ? new SongFiles.Index(cache) : new SongFiles.Index();
        Map<String,SongFiles.Entry> found=new LinkedHashMap<>();
        File usb=getExternalFilesDir("songs");
        int skipped=index.scan(new File(getFilesDir(),"songs"),found);
        if (usb!=null) skipped+=index.scan(usb,found);
        SongFiles.Index.save(cache,found.values());
        JSONArray items=new JSONArray();
        for (SongFiles.Entry song:found.values()) {
            items.put(new JSONObject().put("id",song.id).put("title",displayTitle(song.title,song.id))
                .put("artist",shortText(song.artist)).put("difficulty",shortText(song.difficulty))
                .put("level",song.level).put("bpm",song.bpm));
        }
        local.clear();
        local.putAll(found);
        reply(new JSONObject().put("local",items).put("skipped",skipped));
    }
    private static String displayTitle(String title,String id) {
        return shortText(title).matches(".*[a-zA-Z0-9].*") ? shortText(title) : "Chart "+id.substring(0,Math.min(8,id.length()));
    }
    private static String shortText(String text) {
        return text.substring(0,Math.min(text.length(),128)).replaceAll("[\\p{Cntrl}]"," ");
    }
    private void install(Intent data) throws Exception {
        File root=new File(getFilesDir(),"songs");
        root.mkdirs();
        File stage=Files.createTempDirectory(root.toPath(),".import-").toFile();
        try {
            ClipData clip=data.getClipData();
            int count=clip==null ? 1 : clip.getItemCount();
            if (count>64) throw new IOException();
            int remaining=192*SongFiles.MB;
            for (int i=0;i<count;i++) {
                Uri uri=clip==null ? data.getData() : clip.getItemAt(i).getUri();
                if (uri==null || !"content".equals(uri.getScheme())) throw new IOException();
                String name;
                try (Cursor c=getContentResolver().query(uri,new String[]{OpenableColumns.DISPLAY_NAME},null,null,null)) {
                    if (c==null || !c.moveToFirst()) throw new IOException();
                    name=c.getString(0);
                }
                try (InputStream in=getContentResolver().openInputStream(uri)) {
                    if (count==1 && name.toLowerCase(Locale.ROOT).endsWith(".zip")) SongFiles.extract(stage,in);
                    else if (SongFiles.chart(name)||SongFiles.audio(name)) {
                        SongFiles.save(stage,name,in,Math.min(remaining,SongFiles.chart(name) ? SongFiles.MAX_CHART : SongFiles.MAX_AUDIO));
                        remaining-=new File(stage,SongFiles.path(name)).length();
                    }
                }
            }
            Map<String,SongFiles.Entry> found=new TreeMap<>();
            new SongFiles.Index().scan(stage,found);
            if (found.isEmpty()) throw new IOException();
            String id=SongFiles.digest(String.join("",found.keySet()).getBytes(StandardCharsets.UTF_8));
            File target=new File(root,id);
            if (!target.exists() && !stage.renameTo(target)) throw new IOException();
        } finally { SongFiles.discard(stage); }
        scan(true);
    }

    private void load(SongFiles.Entry song) throws Exception {
        if (song==null) throw new IOException();
        String ksh=song.source();
        File pcm=new File(getCacheDir(),"selected.pcm");
        MediaExtractor extractor=new MediaExtractor();
        MediaCodec decoder=null;
        try (OutputStream out=new BufferedOutputStream(new FileOutputStream(pcm),65536)) {
            extractor.setDataSource(song.music.getAbsolutePath());
            int index=0;
            while (index<extractor.getTrackCount() &&
                   !extractor.getTrackFormat(index).getString(MediaFormat.KEY_MIME).startsWith("audio/")) index++;
            if (index==extractor.getTrackCount()) throw new IOException();
            extractor.selectTrack(index);
            MediaFormat format=extractor.getTrackFormat(index);
            String mime=format.getString(MediaFormat.KEY_MIME);
            SongFiles.Mixer mix=new SongFiles.Mixer(out);
            boolean raw=mime.equals("audio/raw");
            if (!raw) {
                decoder=MediaCodec.createDecoderByType(mime);
                decoder.configure(format,null,null,0);
                decoder.start();
            }
            MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();
            boolean ended=false;
            ByteBuffer direct=raw ? ByteBuffer.allocateDirect(1024*1024) : null;
            long start=System.nanoTime();
            while (true) {
                if (Thread.interrupted() || System.nanoTime()-start>90000000000L) throw new IOException();
                ByteBuffer block;
                int slot=-1;
                if (raw) {
                    direct.clear();
                    int n=extractor.readSampleData(direct,0);
                    if (n<0) break;
                    direct.position(0).limit(n);
                    block=direct;
                    extractor.advance();
                } else {
                    if (!ended) {
                        int input=decoder.dequeueInputBuffer(5000);
                        if (input>=0) {
                            int n=extractor.readSampleData(decoder.getInputBuffer(input),0);
                            ended=n<0;
                            decoder.queueInputBuffer(input,0,Math.max(0,n),ended ? 0 : extractor.getSampleTime(),
                                ended ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                            if (!ended) extractor.advance();
                        }
                    }
                    slot=decoder.dequeueOutputBuffer(info,ended ? 10000 : 0);
                    if (slot==MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) format=decoder.getOutputFormat();
                    if (slot<0) continue;
                    block=decoder.getOutputBuffer(slot);
                }
                if (format.getInteger(MediaFormat.KEY_PCM_ENCODING,AudioFormat.ENCODING_PCM_16BIT)!=AudioFormat.ENCODING_PCM_16BIT)
                    throw new IOException();
                if (block!=null) mix.append(block,format.getInteger(MediaFormat.KEY_SAMPLE_RATE),format.getInteger(MediaFormat.KEY_CHANNEL_COUNT));
                if (!raw) {
                    decoder.releaseOutputBuffer(slot,false);
                    if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0) break;
                }
            }
            if (mix.samples<48000) throw new IOException();
        } finally {
            extractor.release();
            if (decoder!=null) decoder.release();
        }
        try (FileOutputStream file=new FileOutputStream(new File(getCacheDir(),"selected.ksh"))) {
            file.write(ksh.getBytes(StandardCharsets.UTF_8));
        }
        reply(new JSONObject().put("loaded",song.id).put("cache",getCacheDir().getAbsolutePath()));
    }
}
