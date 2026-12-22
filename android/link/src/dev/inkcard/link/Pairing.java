package dev.inkcard.link;

import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.security.interfaces.ECPublicKey;
import java.security.spec.*;
import java.util.*;
import javax.crypto.Cipher;
import javax.crypto.KeyAgreement;
import javax.crypto.spec.*;

/** One foreground pairing. Matches project/ap/net_protocol.c using the
 * platform's JCA providers. The phone never saves the session or Wi-Fi. */
final class Pairing implements AutoCloseable {
    interface Writer { void send(byte[] part) throws Exception; }
    static void packets(int type,byte[] body,Writer sink) throws Exception {
        if(!((type==1&&body.length==65)||(type==2&&body.length>=39&&body.length<=125)))
            throw new IllegalArgumentException();
        for(int at=0;at<body.length;at+=17){
            int size=Math.min(body.length-at,17);
            byte[] piece=new byte[size+3];
            piece[0]=(byte)type;piece[1]=(byte)at;piece[2]=(byte)body.length;
            System.arraycopy(body,at,piece,3,size);
            sink.send(piece);
        }
    }
    private final SecureRandom rng=new SecureRandom();
    private KeyPair mine;
    private byte[] key;
    private boolean board,approved,disposed;
    private long until;
    Pairing() throws GeneralSecurityException {
        KeyPairGenerator gen=KeyPairGenerator.getInstance("EC");
        gen.initialize(new ECGenParameterSpec("secp256r1"),rng);
        mine=gen.generateKeyPair();
    }
    private static void number(byte[] out,int pos,BigInteger n){
        byte[] src=n.toByteArray();
        int len=Math.min(32,src.length);
        System.arraycopy(src,src.length-len,out,pos+32-len,len);
    }
    synchronized byte[] point(){
        if(disposed||mine==null)throw new IllegalStateException();
        ECPoint p=((ECPublicKey)mine.getPublic()).getW();
        byte[] raw=new byte[65];raw[0]=4;
        number(raw,1,p.getAffineX());number(raw,33,p.getAffineY());
        return raw;
    }
    synchronized String exchange(byte[] device) throws GeneralSecurityException {
        if(disposed||mine==null||device.length!=65||device[0]!=4)throw new InvalidKeyException();
        byte[] message=new byte[163],shared=null,proof=null;
        try{
            ECPublicKey client=(ECPublicKey)mine.getPublic();
            ECPoint xy=new ECPoint(new BigInteger(1,Arrays.copyOfRange(device,1,33)),
                                    new BigInteger(1,Arrays.copyOfRange(device,33,65)));
            PublicKey peer=KeyFactory.getInstance("EC").generatePublic(new ECPublicKeySpec(xy,client.getParams()));
            KeyAgreement e=KeyAgreement.getInstance("ECDH");
            e.init(mine.getPrivate());e.doPhase(peer,true);
            shared=e.generateSecret();
            if(shared.length!=32)throw new InvalidKeyException();
            System.arraycopy(shared,0,message,1,32);
            System.arraycopy(point(),0,message,33,65);
            System.arraycopy(device,0,message,98,65);
            MessageDigest hash=MessageDigest.getInstance("SHA-256");
            message[0]=1;proof=hash.digest(message);
            message[0]=2;key=hash.digest(message);
            long value=ByteBuffer.wrap(proof).getInt()&0xffffffffL;
            return String.format(Locale.ROOT,"%06d",value%1000000L);
        }finally{
            mine=null;Arrays.fill(message,(byte)0);
            if(shared!=null)Arrays.fill(shared,(byte)0);
            if(proof!=null)Arrays.fill(proof,(byte)0);
        }
    }
    synchronized void acknowledged(long now){
        if(disposed||key==null)throw new IllegalStateException();
        if(!board){board=true;until=now+300000L;}
    }
    synchronized boolean accept(long now){
        return approved=!disposed&&board&&now<until&&key!=null;
    }
    private static byte[] encode(CharSequence chars,int min,int max) throws CharacterCodingException {
        if(chars.length()>max)throw new IllegalArgumentException();
        for(int i=0;i<chars.length();i++)if(chars.charAt(i)==0)throw new IllegalArgumentException();
        ByteBuffer out=ByteBuffer.allocate(max);
        try{
            java.nio.charset.CharsetEncoder encoder=StandardCharsets.UTF_8.newEncoder();
            java.nio.charset.CoderResult res=encoder.encode(CharBuffer.wrap(chars),out,true);
            if(res.isError())res.throwException();
            if(res.isOverflow()||out.position()<min)throw new IllegalArgumentException();
            return Arrays.copyOf(out.array(),out.position());
        }finally{Arrays.fill(out.array(),(byte)0);}
    }
    static byte[] credentials(CharSequence ssid,CharSequence password) throws CharacterCodingException {
        byte[] a=null,b=null;
        try{
            a=encode(ssid,1,32);b=encode(password,8,63);
            return ByteBuffer.allocate(2+a.length+b.length).put((byte)a.length).put((byte)b.length).put(a).put(b).array();
        }finally{
            if(a!=null)Arrays.fill(a,(byte)0);
            if(b!=null)Arrays.fill(b,(byte)0);
        }
    }
    synchronized byte[] protect(byte[] clear,long now) throws GeneralSecurityException {
        try{
            if(disposed||key==null||!approved||!board||now>=until)throw new IllegalStateException();
            byte[] iv=new byte[12];rng.nextBytes(iv);
            Cipher gcm=Cipher.getInstance("AES/GCM/NoPadding");
            gcm.init(Cipher.ENCRYPT_MODE,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,iv));
            byte[] payload=gcm.doFinal(clear);
            return ByteBuffer.allocate(iv.length+payload.length).put(iv).put(payload).array();
        }finally{
            Arrays.fill(clear,(byte)0);close();
        }
    }
    @Override public synchronized void close(){
        disposed=true;mine=null;approved=board=false;
        if(key!=null){Arrays.fill(key,(byte)0);key=null;}
    }
}
