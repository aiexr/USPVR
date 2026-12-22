import java.awt.*;
import java.awt.font.GlyphVector;
import java.awt.image.BufferedImage;
import java.awt.image.DataBufferByte;
import java.io.*;
import java.nio.charset.Charset;
import java.nio.charset.CharsetEncoder;

class FontAtlas {
    // Preserve the two original 96px ASCII faces in the upper left.
    // A 32px grid fills the rest of the same single-channel texture.
    static final int SIDE=4096, CELL=32, COLUMNS=SIDE/CELL;

    public static void main(String[] args) throws Exception {
        BufferedImage atlas = new BufferedImage(SIDE, SIDE, BufferedImage.TYPE_BYTE_GRAY);
        Graphics2D g = atlas.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setColor(Color.WHITE);
        try (DataOutputStream out = new DataOutputStream(new BufferedOutputStream(new FileOutputStream(args[3])))) {
            for (int face = 0; face < 2; face++) {
                Font font = Font.createFont(Font.TRUETYPE_FONT, new File(args[face])).deriveFont(70f);
                for (int i = 0; i < 96; i++) {
                    GlyphVector glyph = font.createGlyphVector(g.getFontRenderContext(), new char[]{(char)(32+i)});
                    Shape shape = glyph.getOutline((i%16)*96+8, (face*6+i/16)*96+69);
                    g.fill(shape);
                    out.write(Math.round(glyph.getGlyphMetrics(0).getAdvanceX()));
                }
            }
            Font jp = Font.createFont(Font.TRUETYPE_FONT, new File(args[2])).deriveFont(26f);
            japanese(g,jp,out);
            out.write(((DataBufferByte)atlas.getRaster().getDataBuffer()).getData());
        }
        g.dispose();
    }

    private static void japanese(Graphics2D g, Font font, DataOutputStream out) throws IOException {
        CharsetEncoder jis = Charset.forName("x-SJIS_0213").newEncoder();
        CharsetEncoder windows = Charset.forName("windows-31j").newEncoder();
        int[] cells = new int[COLUMNS*COLUMNS];
        int slot=0, count=0;
        g.setStroke(new BasicStroke(.55f,BasicStroke.CAP_ROUND,BasicStroke.JOIN_ROUND));
        for (int cp=0xa0; cp<0x30000; cp++) {
            if (!font.canDisplay(cp)) continue;
            String ch=new String(Character.toChars(cp));
            // Include punctuation, kana, full-width forms and both Japanese
            // repertoires. Use Japanese glyph forms even on non-Japanese hosts.
            if (cp>=0x3400 && !(cp>=0xff00 && cp<=0xffef) &&
                !jis.canEncode(ch) && !windows.canEncode(ch)) continue;
            if (slot/COLUMNS<1152/CELL && slot%COLUMNS<1536/CELL) slot+=1536/CELL;
            if (slot>=cells.length) throw new IOException("Japanese atlas full");
            GlyphVector glyph=font.createGlyphVector(g.getFontRenderContext(),ch);
            g.setClip(slot%COLUMNS*CELL+1,slot/COLUMNS*CELL+1,CELL-2,CELL-2);
            Shape shape=glyph.getOutline(slot%COLUMNS*CELL+3,slot/COLUMNS*CELL+26);
            g.fill(shape);
            g.draw(shape);
            // Big-endian Unicode scalar plus one byte of advance in ASCII layout units.
            int width=Math.round(2*glyph.getGlyphMetrics(0).getAdvanceX());
            cells[slot++]=(cp<<8)|width;
            count++;
        }
        for (int cell:cells) out.writeInt(cell);
        System.out.println("Baked "+count+" Japanese and symbol glyphs");
    }
}
