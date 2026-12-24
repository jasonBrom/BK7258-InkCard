package dev.inkcard.link;

import java.io.BufferedOutputStream;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;

public final class Phone {
    public static void main(String[] args) throws Exception {
        Path dir = Path.of(args[0]);
        byte[] img = Files.readAllBytes(dir.resolve("IMG001.BIN"));
        byte[] master = Halftone.unpack(img);
        byte[] source = Files.readAllBytes(dir.resolve("source.luma"));
        if (!Arrays.equals(img, Halftone.pack(source,1))) throw new AssertionError("BKG4 packer mismatch");
        Files.write(dir.resolve("phone.fixed"), Halftone.raster(source,480,800,1));
        ByteBuffer bytes = ByteBuffer.wrap(Files.readAllBytes(dir.resolve("input.rgba")));
        int[] argb = new int[bytes.remaining() / 4];
        for (int i = 0; i < argb.length; i++) argb[i] = Integer.rotateRight(bytes.getInt(), 8);
        int[] reduced = new int[128*136];
        for (int y=0; y<136; y++)
            Halftone.quarters(Arrays.copyOfRange(argb, y*512, y*512+512), reduced, 128, y*128);
        try (var raw = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.bkg")));
             var out = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.mono")));
             var gray = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.gray")));
             var deep = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.deep")));
             var small = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.super")));
             var luma = new BufferedOutputStream(Files.newOutputStream(dir.resolve("phone.luma")))) {
            for (int contrast = 50; contrast <= 200; contrast += 5) {
                luma.write(Halftone.luma(argb, contrast));
                small.write(Halftone.luma(reduced, contrast));
                byte[] tones = Halftone.adjust(master, contrast);
                for (int method = 1; method <= 4; method++) {
                    byte[] file = Halftone.pack(tones, method);
                    if (contrast == 100 && method == 1 && !Arrays.equals(file, img))
                        throw new AssertionError("BKG4 round trip");
                    if (method == 1) {
                        byte[] light = Halftone.unpack(file);
                        gray.write(Halftone.grayProof(light, 1));
                        gray.write(Halftone.grayProof(light, 2));
                        deep.write(Halftone.grayProof(light, 3));
                    }
                    raw.write(file);
                    out.write(Halftone.preview(file));
                }
            }
        }
        if (!Arrays.equals(master, Halftone.unpack(img))) throw new AssertionError("changed input");
    }
}
