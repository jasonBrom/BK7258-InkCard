package dev.inkcard.link;

import java.io.*;
import java.security.KeyPair;
import java.util.*;
import java.util.zip.CRC32;
import javax.crypto.SecretKey;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.Channel.*;

/** A paired sink. Every handshake and AEAD tag is checked without a phone. */
public final class WindowTest {
    static class Board implements Channel.Wire {
        final KeyPair phone;
        int sessions,frames,commits,closed,flushes,size,position,end;
        boolean pushing;
        SecretKey key;
        byte[] pending;
        CRC32 crc=new CRC32();
        Board(KeyPair pair){phone=pair;}
        public void close(){}
        public byte[] read(int n,int ms){
            byte[] r=pending;pending=null;
            assert r!=null&&r.length==n;
            return r;
        }
        void receipt(int phase)throws Exception{
            byte[] r=new byte[32];copy(r,0,utf("ICF1"));r[4]=(byte)phase;be(r,8,position);
            pending=crypt(key,true,'F',phase,phase==2?position:0,r);
        }
        public void write(byte[] data,boolean hello)throws Exception{
            assert pending==null;
            if(hello){
                sessions++;pushing=false;
                assert "IC21".equals(string(data,0,4));
                KeyPair challenge=create();
                key=derive(phone,point(challenge.getPublic()),null);
                pending=Arrays.copyOf(data,69);copy(pending,4,point(challenge.getPublic()));
            }else if(pushing){
                frames++;
                byte[] row=crypt(key,false,'B',0,position,data);
                assert row.length==(this instanceof CableWire?192:Math.min(4096,end-position));
                int n=Math.min(end-position,row.length);
                crc.update(row,0,n);position+=n;
                if(position==end)receipt(1);
                else if(this instanceof CableWire)receipt(2);
            }else{
                byte[] q=crypt(key,false,'C',0,0,data);
                if(q[0]=='B'){
                    assert q[1]==5&&get(q,4)==position;
                    end=position+get(q,16);assert end<=size&&end>position;
                    pushing=true;receipt(0);return;
                }
                byte[] a=Arrays.copyOf(q,192);
                a[2]=q[1];a[1]=0;a[3]=1;
                switch(q[1]){
                    case 4:
                        size=get(q,8);position=0;crc.reset();put(a,4,0);
                        copy(a,16,utf("B4K1"));a[20]=q[5];break;
                    case 16:assert position==get(q,4);flushes++;break;
                    case 6:assert position==size&&(int)crc.getValue()==get(q,12);commits++;break;
                    case 10:closed++;break;
                    default:throw new AssertionError();
                }
                pending=crypt(key,true,'S',0,0,a);
            }
        }
    }
    static class Usb extends Board implements CableWire {Usb(KeyPair p){super(p);}}
    public static void main(String[] args)throws Exception{
        KeyPair p=create();
        Board board=new Board(p);
        Card c=new Card(new Channel(p,1,null,()->board));
        Progress bar=(n,total)->{assert n>=0&&n<=total;};
        byte[] pixels=new byte[48000];new Random(77).nextBytes(pixels);
        byte[] photo=Media.photo(pixels);
        c.project(photo,bar);
        assert board.sessions==3&&board.frames==12&&board.commits==1;
        Usb usb=new Usb(p);
        new Card(new Channel(p,1,usb,null)).transfer(PHOTO,1,photo,false,false,bar);
        assert usb.frames==251&&usb.commits==1&&usb.sessions==3;
        byte[] data=new byte[5*1024*1024+67];
        Arrays.fill(data,(byte)'k');
        Original book=Original.inspect(new ByteArrayInputStream(data),18);
        c.uploadBook(new ByteArrayInputStream(data),book,1,bar);
        assert board.commits==2&&board.flushes==21;
        try{
            c.uploadBook(new ByteArrayInputStream(data),book,2,(n,total)->{
                if(n>WINDOW)throw new InterruptedException();
            });
            throw new AssertionError();
        }catch(InterruptedException expected){}
        assert board.closed==1&&board.commits==2;
        data[555]^=1;
        try{c.uploadBook(new ByteArrayInputStream(data),book,3,bar);throw new AssertionError();}
        catch(IOException expected){}
        assert board.closed==2&&board.commits==2;
        System.out.println("PASS B5 48,012-byte photo, 12 LAN blocks, 251 USB blocks, 21 book windows, cancel, changed source");
    }
}
