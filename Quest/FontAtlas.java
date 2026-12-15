import java.awt.*;
import java.awt.font.GlyphVector;
import java.awt.image.BufferedImage;
import java.awt.image.DataBufferByte;
import java.io.*;

// Bake the menu glyphs with the build JDK. The APK needs no font rasterizer.
class FontAtlas {
    public static void main(String[] args) throws Exception {
        Font font = Font.createFont(Font.TRUETYPE_FONT, new File(args[0])).deriveFont(68f);
        BufferedImage atlas = new BufferedImage(16*96, 6*96, BufferedImage.TYPE_BYTE_GRAY);
        Graphics2D g = atlas.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setColor(Color.WHITE);
        g.setStroke(new BasicStroke(2.2f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        try (FileOutputStream out = new FileOutputStream(args[1])) {
            for (int i = 0; i < 96; i++) {
                GlyphVector glyph = font.createGlyphVector(g.getFontRenderContext(), new char[]{(char)(32+i)});
                Shape shape = glyph.getOutline((i%16)*96+8, (i/16)*96+69);
                g.fill(shape);
                g.draw(shape);
                out.write(Math.round(glyph.getGlyphMetrics(0).getAdvanceX()));
            }
            out.write(((DataBufferByte)atlas.getRaster().getDataBuffer()).getData());
        }
        g.dispose();
    }
}
