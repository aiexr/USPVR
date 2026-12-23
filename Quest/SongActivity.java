package dev.uscvr.rhythm;

import android.app.NativeActivity;
import android.content.*;
import android.database.Cursor;
import android.media.*;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.view.InputDevice;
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

    // Android device numbers may change on every connection. Only restore
    // bindings when the corresponding physical interfaces are present.
    private void saveController(int keys, int axes, String binding) {
        InputDevice buttons=InputDevice.getDevice(keys);
        InputDevice knobs=axes<0 ? null : InputDevice.getDevice(axes);
        if (buttons==null || (axes>=0 && knobs==null)) return;
        getSharedPreferences("controller",MODE_PRIVATE).edit()
            .putString("keys",buttons.getDescriptor())
            .putString("axes",knobs==null ? "" : knobs.getDescriptor())
            .putString("binding",binding).apply();
    }

    private String restoreController() {
        SharedPreferences prefs=getSharedPreferences("controller",MODE_PRIVATE);
        String keys=prefs.getString("keys",""), axes=prefs.getString("axes","");
        if (keys.isEmpty()) return null;
        int buttons=-1, knobs=-1;
        for (int id:InputDevice.getDeviceIds()) {
            InputDevice device=InputDevice.getDevice(id);
            if (device==null || id<=0) continue;
            if (keys.equals(device.getDescriptor())) buttons=id;
            if (axes.equals(device.getDescriptor())) knobs=id;
        }
        if (buttons<0 || (!axes.isEmpty() && knobs<0)) return null;
        return buttons+" "+knobs+" "+prefs.getString("binding","");
    }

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
    private final ExecutorService artwork=Executors.newSingleThreadExecutor();
    private final ExecutorService previews=Executors.newSingleThreadExecutor();
    private volatile Map<String,SongFiles.Entry> local=Collections.emptyMap();
    private volatile byte[] jacketData;
    private volatile boolean cancelLoad;
    private volatile File wantedMusic;
    private volatile int previewGeneration;
    private byte[] previewData;

    public byte[] pollJacket() {
        byte[] result=jacketData;
        if (result!=null) jacketData=null;
        return result;
    }
    public synchronized byte[] pollPreview() {
        byte[] result=previewData;
        previewData=null;
        return result;
    }
    private static byte[] jacket(SongFiles.Entry entry) throws IOException {
        File file=entry==null ? null : entry.jacket();
        if (file==null) return new byte[0];
        byte[] bytes=SongFiles.read(new FileInputStream(file),SongFiles.MAX_IMAGE);
        BitmapFactory.Options options=new BitmapFactory.Options();
        options.inJustDecodeBounds=true;
        BitmapFactory.decodeByteArray(bytes,0,bytes.length,options);
        int side=Math.max(options.outWidth,options.outHeight);
        if (side>8192 || side<=0) return new byte[0];
        options.inJustDecodeBounds=false;
        options.inSampleSize=1;
        while (side/options.inSampleSize>512) options.inSampleSize*=2;
        Bitmap image=BitmapFactory.decodeByteArray(bytes,0,bytes.length,options);
        if (image==null) return new byte[0];
        Bitmap tile=Bitmap.createScaledBitmap(image,256,256,true);
        if (tile!=image) image.recycle();
        int[] pixels=new int[256*256];
        tile.getPixels(pixels,0,256,0,0,256,256);
        tile.recycle();
        ByteBuffer rgba=ByteBuffer.allocate(pixels.length*4);
        for (int pixel:pixels) rgba.putInt((pixel<<8)|(pixel>>>24));
        return rgba.array();
    }
    private synchronized void preview(String id) {
        final int generation=++previewGeneration;
        previewData=null;
        if (id.isEmpty()) return;
        previews.execute(() -> {
            if (generation!=previewGeneration) return;
            byte[] result;
            try {
                if (id.equals("Switchyard") || id.equals("Undertow") || id.equals("elise-v1")) {
                    String name=id.equals("elise-v1") ? "Elise" : id;
                    try (InputStream in=getAssets().open(name+".pcm")) {
                        byte[] bytes=new byte[10*96000];
                        int used=0;
                        while (used<bytes.length) {
                            int n=in.read(bytes,used,bytes.length-used);
                            if (n<=0) break;
                            used+=n;
                        }
                        result=Arrays.copyOf(bytes,used);
                    }
                } else {
                    SongFiles.Entry song=local.get(id);
                    if (song==null) throw new IOException();
                    song.source();
                    ByteArrayOutputStream out=new ByteArrayOutputStream(song.lengthMs()*96);
                    decode(song,out,true,()->generation!=previewGeneration);
                    result=out.toByteArray();
                }
            } catch (Exception failed) { result=new byte[0]; }
            synchronized (this) {
                if (generation==previewGeneration) previewData=result;
            }
        });
    }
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
        if (op.equals("focus")) {
            SongFiles.Entry song=local.get(arg);
            wantedMusic=song==null ? null : song.music;
            preview("");
            return;
        }
        if (op.equals("load")) cancelLoad=false;
        if (op.equals("cancelLoad")) cancelLoad=true;
        else if (op.equals("preview")) preview(arg);
        else if (op.equals("warm")) {
            // Share the single worker with load so a click joins work already
            // in progress. A speculative failure never replaces a user reply.
            worker.execute(() -> {
                SongFiles.Entry song=local.get(arg);
                if (song==null || !song.music.equals(wantedMusic)) return;
                try {
                    song.source();
                    SongFiles.audioCache(getCacheDir(),song.music,out->decode(song,out,false,()->!song.music.equals(wantedMusic)));
                } catch (Exception ignored) { /* Retry on explicit selection. */ }
            });
        } else if (op.equals("jacket")) {
            artwork.execute(() -> {
                try { jacketData=jacket(local.get(arg)); }
                catch (Exception invalid) { jacketData=new byte[0]; }
            });
        } else if (op.equals("radar")) {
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
        artwork.shutdownNow();
        previews.shutdownNow();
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
        File cache=new File(getCacheDir(),"song-index-v3");
        SongFiles.Index index=useCache ? new SongFiles.Index(cache) : new SongFiles.Index();
        Map<String,SongFiles.Entry> found=new LinkedHashMap<>();
        File usb=getExternalFilesDir("songs");
        if (!useCache) SongFiles.discard(new File(getCacheDir(),"pcm-v1"));
        int skipped=index.scan(new File(getFilesDir(),"songs"),found);
        if (usb!=null) skipped+=index.scan(usb,found);
        Romaji romaji=new Romaji(()->getAssets().open("readings.tsv"));
        JSONArray items=new JSONArray();
        for (SongFiles.Entry song:found.values()) {
            items.put(new JSONObject().put("id",song.id).put("title",SongFiles.displayTitle(song.title,song.id))
                .put("artist",SongFiles.shortText(song.artist)).put("difficulty",SongFiles.shortText(song.difficulty))
                .put("aliases",song.aliases(romaji)).put("folder",song.folder).put("favoriteId",song.favoriteId())
                .put("level",song.level).put("bpm",song.bpm));
        }
        SongFiles.Index.save(cache,found.values());
        local=found;
        reply(new JSONObject().put("local",items).put("skipped",skipped));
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
                    else if (SongFiles.limit(name)>0) {
                        SongFiles.save(stage,name,in,Math.min(remaining,SongFiles.limit(name)));
                        remaining-=new File(stage,SongFiles.path(name)).length();
                    }
                }
            }
            Map<String,SongFiles.Entry> found=new TreeMap<>();
            new SongFiles.Index().scan(stage,found);
            if (found.isEmpty()) throw new IOException();
            String id=SongFiles.digest(String.join("",found.keySet()).getBytes(StandardCharsets.UTF_8));
            File target=new File(root,id);
            if (!target.exists()) {
                if (!stage.renameTo(target)) throw new IOException();
            } else {
                // An earlier import may have discarded the jacket. Restore
                // only missing artwork, never overwrite an existing song.
                for (SongFiles.Entry entry:found.values()) {
                    try {
                        File image=entry.jacket();
                        if (image==null) continue;
                        File dest=new File(target,stage.getCanonicalFile().toPath().relativize(image.toPath()).toString());
                        if (!dest.getCanonicalFile().toPath().startsWith(target.getCanonicalFile().toPath())) continue;
                        dest.getParentFile().mkdirs();
                        if (!dest.exists()) Files.copy(image.toPath(),dest.toPath());
                    } catch (IOException invalid) { /* Optional artwork. */ }
                }
            }
        } finally { SongFiles.discard(stage); }
        scan(true);
    }

    private void load(SongFiles.Entry song) throws Exception {
        if (song==null) throw new IOException();
        String ksh=java.text.Normalizer.normalize(song.source(),java.text.Normalizer.Form.NFC);
        File pcm=SongFiles.audioCache(getCacheDir(),song.music,out->decode(song,out,false,()->cancelLoad));
        try (FileOutputStream file=new FileOutputStream(new File(getCacheDir(),"selected.ksh"))) {
            file.write(ksh.getBytes(StandardCharsets.UTF_8));
        }
        reply(new JSONObject().put("loaded",song.id).put("cache",getCacheDir().getAbsolutePath()).put("pcm",pcm.getAbsolutePath()));
    }

    private static native boolean decodeVorbis(int fd,SongFiles.Mixer mixer,
                                                java.util.function.BooleanSupplier cancelled);

    // Full loads and short, cancellable auditions share format handling.
    private static void decode(SongFiles.Entry song,OutputStream out,boolean preview,
                               java.util.function.BooleanSupplier cancelled) throws IOException {
        final long targetUs=preview ? song.offsetMs()*1000L : 0;
        SongFiles.Mixer mix=new SongFiles.Mixer(out);
        if (!preview && song.music.getName().toLowerCase(Locale.ROOT).endsWith(".ogg")) {
            System.loadLibrary("uscvr");
            try (android.os.ParcelFileDescriptor file=android.os.ParcelFileDescriptor.open(
                    song.music,android.os.ParcelFileDescriptor.MODE_READ_ONLY)) {
                if (decodeVorbis(file.getFd(),mix,cancelled)) {
                    if (mix.samples<48000) throw new IOException("Short audio");
                    return;
                }
            }
        }
        MediaExtractor extractor=new MediaExtractor();
        MediaCodec decoder=null;
        try {
            extractor.setDataSource(song.music.getAbsolutePath());
            int index=0;
            while (index<extractor.getTrackCount() &&
                   !extractor.getTrackFormat(index).getString(MediaFormat.KEY_MIME).startsWith("audio/")) index++;
            if (index==extractor.getTrackCount()) throw new IOException();
            extractor.selectTrack(index);
            MediaFormat format=extractor.getTrackFormat(index);
            if (targetUs>0 && (!format.containsKey(MediaFormat.KEY_DURATION) ||
                format.getLong(MediaFormat.KEY_DURATION)>targetUs))
                extractor.seekTo(targetUs,MediaExtractor.SEEK_TO_PREVIOUS_SYNC);
            else if (targetUs>0) throw new IOException();
            String mime=format.getString(MediaFormat.KEY_MIME);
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
                if (cancelled.getAsBoolean()) throw new InterruptedIOException();
                if (preview && mix.samples>=song.lengthMs()*48L) break;
                long timestamp;
                ByteBuffer block;
                int slot=-1;
                if (raw) {
                    timestamp=extractor.getSampleTime();
                    direct.clear();
                    int n=extractor.readSampleData(direct,0);
                    if (n<0) break;
                    direct.position(0).limit(n);
                    block=direct;
                    extractor.advance();
                } else {
                    if (!ended) {
                        int input=decoder.dequeueInputBuffer(500);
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
                    timestamp=info.presentationTimeUs;
                    block=decoder.getOutputBuffer(slot);
                }
                if (format.getInteger(MediaFormat.KEY_PCM_ENCODING,AudioFormat.ENCODING_PCM_16BIT)!=AudioFormat.ENCODING_PCM_16BIT)
                    throw new IOException();
                if (block!=null && block.hasRemaining()) {
                    int rate=format.getInteger(MediaFormat.KEY_SAMPLE_RATE);
                    int channels=format.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
                    if (preview && timestamp<targetUs && mix.samples==0) {
                        long skip=(targetUs-timestamp)*rate/1000000*channels*2;
                        block.position(block.position()+(int)Math.min(block.remaining(),skip));
                    }
                    mix.append(block,rate,channels);
                }
                if (!raw) {
                    decoder.releaseOutputBuffer(slot,false);
                    if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0) break;
                }
            }
            if (mix.samples<(preview ? 1 : 48000)) throw new IOException();
        } finally {
            extractor.release();
            if (decoder!=null) decoder.release();
        }
    }
}
