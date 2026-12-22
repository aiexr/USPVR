package dev.uscvr.rhythm;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.*;

// Created on the library worker for one scan. Never changes displayed metadata.
final class Romaji {
    interface Source { InputStream open() throws IOException; }
    private final Source source;
    private String[] buckets;
    Romaji(Source source) { this.source=source; }

    // One string per initial kanji, longest word first. Avoid keeping hundreds
    // of thousands of Java objects alive for a dictionary used only during scans.
    private void load() throws IOException {
        buckets=new String[65536];
        try (BufferedReader in=new BufferedReader(new InputStreamReader(
                source.open(),StandardCharsets.UTF_8))) {
            StringBuilder group=new StringBuilder();
            char first=0;
            for (String row; (row=in.readLine())!=null;) {
                if (first!=row.charAt(0)) {
                    if (first!=0) buckets[first]=group.toString();
                    first=row.charAt(0);
                    group.setLength(0);
                }
                group.append(row).append('\n');
            }
            buckets[first]=group.toString();
        }
    }

    private static final Map<String,String> syllables=new HashMap<>();
    static {
        String[] rows={
            "アイウエオ a i u e o","ァィゥェォ a i u e o","カキクケコ ka ki ku ke ko",
            "ガギグゲゴ ga gi gu ge go","サシスセソ sa shi su se so","ザジズゼゾ za ji zu ze zo",
            "タチツテト ta chi tsu te to","ダヂヅデド da ji zu de do","ナニヌネノ na ni nu ne no",
            "ハヒフヘホ ha hi fu he ho","バビブベボ ba bi bu be bo","パピプペポ pa pi pu pe po",
            "マミムメモ ma mi mu me mo","ヤユヨャュョ ya yu yo ya yu yo","ラリルレロ ra ri ru re ro",
            "ワヰヱヲンヴヵヶヮ wa i e wo n vu ka ke wa"};
        for (String row:rows) {
            String[] parts=row.split(" ");
            for (int i=0;i<parts[0].length();i++)
                syllables.put(parts[0].substring(i,i+1),parts[i+1]);
        }
        for (String pair:"キky ギgy シsh ジj チch ヂj ニny ヒhy ビby ピpy ミmy リry".split(" ")) {
            for (int i=0;i<4;i++) syllables.put(pair.substring(0,1)+"ャュョェ".charAt(i),
                                                pair.substring(1)+"auoe".charAt(i));
        }
        for (String pair:("ファfa フィfi フェfe フォfo フュfyu ティti ディdi トゥtu ドゥdu "+
                "ウィwi ウェwe ウォwo ヴァva ヴィvi ヴェve ヴォvo ヴュvyu ツァtsa ツェtse ツォtso イェye").split(" "))
            syllables.put(pair.substring(0,2),pair.substring(2));
    }

    private static String latin(String kana) {
        StringBuilder text=new StringBuilder();
        boolean doubleNext=false;
        for (int i=0;i<kana.length();i++) {
            char c=kana.charAt(i);
            if (c=='ッ') { doubleNext=true; continue; }
            if (c=='ー' && text.length()>0) {
                char last=text.charAt(text.length()-1);
                if ("aeiou".indexOf(last)>=0) text.append(last);
                continue;
            }
            String sound=i+1<kana.length() ? syllables.get(kana.substring(i,i+2)) : null;
            if (sound!=null) i++;
            else sound=syllables.get(String.valueOf(c));
            if (sound!=null) {
                if (doubleNext) text.append(sound.startsWith("ch") ? 't' : sound.charAt(0));
                text.append(sound);
            } else if (c<128 && Character.isLetterOrDigit(c)) text.append(c);
            doubleNext=false;
        }
        return text.toString().toLowerCase(Locale.ROOT);
    }

    String aliases(String value) throws IOException {
        String text=Normalizer.normalize(SongFiles.shortText(value),Normalizer.Form.NFKC);
        if (text.equals(value) && text.chars().allMatch(c->c<128)) return "";
        List<StringBuilder> readings=new ArrayList<>();
        readings.add(new StringBuilder());
        for (int i=0;i<text.length();) {
            char c=text.charAt(i);
            if (c>='一' && c<='鿿' && buckets==null) load();
            String bucket=buckets==null ? null : buckets[c];
            String kana=String.valueOf(c>='ぁ' && c<='ゖ' ? (char)(c+96) : c);
            String other=null;
            int length=1;
            if (bucket!=null) {
                for (int pos=0;pos<bucket.length();) {
                    int tab=bucket.indexOf('\t',pos), end=bucket.indexOf('\n',tab);
                    if (text.regionMatches(i,bucket,pos,tab-pos)) {
                        length=tab-pos;
                        int split=bucket.indexOf('\t',tab+1);
                        if (split<0 || split>end) split=end;
                        kana=bucket.substring(tab+1,split);
                        if (split<end) other=bucket.substring(split+1,end);
                        break;
                    }
                    pos=end+1;
                }
            }
            // Keep common alternate pronunciations without exponential growth.
            if (c=='は') other="ワ";
            if (c=='を') other="オ";
            StringBuilder alternate=other!=null && readings.size()<6
                ? new StringBuilder(readings.get(0)).append(other) : null;
            for (StringBuilder reading:readings) reading.append(kana);
            if (alternate!=null) readings.add(alternate);
            i+=length;
        }
        Set<String> result=new LinkedHashSet<>();
        for (StringBuilder reading:readings) {
            String word=latin(reading.toString());
            result.add(word);
            // Both toukyou and tokyo work without typing a macron.
            result.add(word.replace("ou","o").replace("oo","o").replace("uu","u")
                           .replace("aa","a").replace("ee","e").replace("ii","i"));
        }
        return String.join(" ",result);
    }
}
