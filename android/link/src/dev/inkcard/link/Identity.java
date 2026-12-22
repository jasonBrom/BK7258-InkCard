package dev.inkcard.link;

import android.content.*;
import android.security.keystore.*;
import android.util.Base64;
import java.io.*;
import java.security.*;
import java.security.spec.*;
import java.util.Arrays;
import javax.crypto.*;
import javax.crypto.spec.*;
import static dev.inkcard.link.Card.*;

/** Wrap the controller's PKCS#8 key with an installation-local KeyStore AES
 * key. No credentials in NFC payloads, Intent extras, storage exports or logs. */
final class Identity {
    private static final String ALIAS="dev.inkcard.controller.1";
    private static final byte[] APP=utf("InkCard/Controller/v1");
    private final SharedPreferences prefs;
    Identity(Context context){prefs=context.getSharedPreferences("controller",Context.MODE_PRIVATE);}
    int slot(){return prefs.getInt("slot",-1);}
    String host(){return Channel.routerCandidate(null,prefs.getString("host",""),false);}
    boolean exists(){return prefs.contains("box");}
    void remember(int slot,String host)throws IOException{
        SharedPreferences.Editor edit=prefs.edit().putInt("slot",slot);
        if(host!=null&&!host.isEmpty())edit.putString("host",host);
        require(edit.commit(),"无法记录授权槽位，请稍后重新连接");
    }
    synchronized void forget()throws Exception{
        KeyStore store=KeyStore.getInstance("AndroidKeyStore");store.load(null);
        if(store.containsAlias(ALIAS))store.deleteEntry(ALIAS);
        require(prefs.edit().clear().commit(),"未能清除本机配对");
    }
    synchronized KeyPair keys(boolean allowCreate)throws Exception{
        KeyStore store=KeyStore.getInstance("AndroidKeyStore");store.load(null);
        SecretKey key=(SecretKey)store.getKey(ALIAS,null);
        if(!exists()){
            require(allowCreate,"请先完成本机配对");
            if(key==null){
                KeyGenerator gen=KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES,"AndroidKeyStore");
                gen.init(new KeyGenParameterSpec.Builder(ALIAS,KeyProperties.PURPOSE_DECRYPT|KeyProperties.PURPOSE_ENCRYPT)
                    .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setKeySize(256)
                    .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
                key=gen.generateKey();
            }
            KeyPair pair=Channel.create();
            Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");cipher.init(Cipher.ENCRYPT_MODE,key);
            byte[] pub=pair.getPublic().getEncoded(),pk=pair.getPrivate().getEncoded(),wrapped;
            try{
                cipher.updateAAD(APP);cipher.updateAAD(pub);
                wrapped=cipher.doFinal(pk);
            }finally{Arrays.fill(pk,(byte)0);}
            require(prefs.edit().putString("box",encode(wrapped)).putString("pub",encode(pub))
                .putString("iv",encode(cipher.getIV())).putInt("slot",-1).commit(),"本机无法保存配对密钥");
        }
        require(key!=null,"本机配对密钥已丢失，请先移除旧配对");
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE,key,new GCMParameterSpec(128,decode("iv")));
        byte[] pub=decode("pub");cipher.updateAAD(APP);cipher.updateAAD(pub);
        byte[] pk=cipher.doFinal(decode("box"));
        try{
            KeyFactory f=KeyFactory.getInstance("EC");
            return new KeyPair(f.generatePublic(new X509EncodedKeySpec(pub)),f.generatePrivate(new PKCS8EncodedKeySpec(pk)));
        }finally{Arrays.fill(pk,(byte)0);}
    }
    private String encode(byte[] a){return Base64.encodeToString(a,Base64.NO_WRAP);}
    private byte[] decode(String field){return Base64.decode(prefs.getString(field,""),Base64.NO_WRAP);}
}
