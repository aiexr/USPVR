import java.awt.*;
import java.awt.font.GlyphVector;
import java.awt.image.BufferedImage;
import java.awt.image.DataBufferByte;
import java.io.*;

// Bake both faces into one texture. Each face occupies six rows of ASCII.
class FontAtlas {
    public static void main(String[] args) throws Exception {
        BufferedImage atlas = new BufferedImage(16*96, 12*96, BufferedImage.TYPE_BYTE_GRAY);
        Graphics2D g = atlas.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setColor(Color.WHITE);
        try (FileOutputStream out = new FileOutputStream(args[2])) {
            for (int face = 0; face < 2; face++) {
                Font font = Font.createFont(Font.TRUETYPE_FONT, new File(args[face])).deriveFont(70f);
                for (int i = 0; i < 96; i++) {
                    GlyphVector glyph = font.createGlyphVector(g.getFontRenderContext(), new char[]{(char)(32+i)});
                    Shape shape = glyph.getOutline((i%16)*96+8, (face*6+i/16)*96+69);
                    g.fill(shape);
                    out.write(Math.round(glyph.getGlyphMetrics(0).getAdvanceX()));
                }
            }
            out.write(((DataBufferByte)atlas.getRaster().getDataBuffer()).getData());
        }
        g.dispose();
    }
}
