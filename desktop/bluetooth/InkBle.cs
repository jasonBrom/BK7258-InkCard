// A narrow Windows GATT adapter. Only the encrypted channel of an
// InkCard peripheral is exposed. Private keys stay in the Go process.
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Collections.Generic;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Devices.Bluetooth.GenericAttributeProfile;


internal sealed class InkBle
{
    static readonly Guid Service = new Guid("52a80000-6386-45a5-94a2-a768b77e55b1");
    static readonly Guid Channel = new Guid("52a80008-6386-45a5-94a2-a768b77e55b1");
    static async Task<ulong> Locate()
    {
        var scan = new BluetoothLEAdvertisementWatcher();
        var addresses = new HashSet<ulong>();
        var ready = new TaskCompletionSource<ulong>(TaskCreationOptions.RunContinuationsAsynchronously);
        scan.ScanningMode = BluetoothLEScanningMode.Active;
        scan.Received += (sender, e) => {
            if (e.Advertisement.LocalName != "InkCard" || !e.Advertisement.ServiceUuids.Contains(Service)) return;
            lock (addresses) { addresses.Add(e.BluetoothAddress); ready.TrySetResult(e.BluetoothAddress); }
        };
        scan.Start();
        try
        {
            if (await Task.WhenAny(ready.Task, Task.Delay(14500)) != ready.Task) throw new IOException("not-found");
            await Task.Delay(700);
            lock (addresses) { if (addresses.Count != 1) throw new IOException("multiple"); }
            return await ready.Task;
        }
        finally {scan.Stop();}
    }
    static byte id=1;
    static async Task<byte[]> Transact(GattCharacteristic pipe,byte[] packet)
    {
        int n = packet.Length;
        if (n==4 || n==69) {
            if (n==4 && Encoding.ASCII.GetString(packet)!="ICM1" &&
                !(Encoding.ASCII.GetString(packet,0,3)=="IC2" && packet[3]>=48 && packet[3]<=51)) throw new IOException("header");
            if (n==69 && Encoding.ASCII.GetString(packet,0,4)!="IC2P") throw new IOException("header");
            id=(byte)(1+id%255);
        } else if(n!=208)throw new IOException("length");
        for(int at=0;at<n;at+=18) {
            int len=Math.Min(n-at,18);
            var msg=new byte[len+2];
            msg[0]=id;msg[1]=(byte)(at/18);
            Buffer.BlockCopy(packet,at,msg,2,len);
            if(await pipe.WriteValueAsync(msg.AsBuffer(),GattWriteOption.WriteWithResponse)!=GattCommunicationStatus.Success) throw new IOException("write");
        }
        var result=new byte[n==208?208:69];
        DateTime end=DateTime.UtcNow.AddSeconds(n==208?100:9);
        for(int pos=0;pos<result.Length;) {
            if(DateTime.UtcNow>end)throw new IOException("timeout");
            var read=await pipe.ReadValueAsync(BluetoothCacheMode.Uncached);
            if(read.Status!=GattCommunicationStatus.Success)throw new IOException("read");
            byte[] part=read.Value.ToArray();
            if(part.Length==0 || part[0]==0){await Task.Delay(42);continue;}
            if(part.Length!=2+Math.Min(18,result.Length-pos) || part[0]!=id || 18*part[1]!=pos)throw new IOException("order");
            Buffer.BlockCopy(part,2,result,pos,part.Length-2);pos+=part.Length-2;
        }
        return result;
    }
    static async Task Run()
    {
        var address=await Locate();
        using(var dev=await BluetoothLEDevice.FromBluetoothAddressAsync(address)) {
            if(dev==null)throw new IOException("connect");
            var services=await dev.GetGattServicesForUuidAsync(Service,BluetoothCacheMode.Uncached);
            if(services.Status!=GattCommunicationStatus.Success || services.Services.Count!=1)throw new IOException("service");
            using(var svc=services.Services[0]) {
                var list=await svc.GetCharacteristicsForUuidAsync(Channel,BluetoothCacheMode.Uncached);
                if(list.Status!=GattCommunicationStatus.Success || list.Characteristics.Count!=1)throw new IOException("channel");
                var pipe=list.Characteristics[0];
                Console.WriteLine("INKBLE1");
                while(true) {
                    string input=Console.ReadLine();if(input==null || input=="end")return;
                    if(input.Length>280)throw new IOException("length");
                    byte[] payload=Convert.FromBase64String(input);
                    var reply=await Transact(pipe,payload);
                    Console.WriteLine(Convert.ToBase64String(reply));
                }
            }
        }
    }
    public static int Main() {
        try { Run().GetAwaiter().GetResult();return 0; }
        catch(IOException ex){Console.WriteLine("ERR "+ex.Message);return 1;}
        catch(Exception ex){Console.WriteLine("ERR runtime-"+ex.GetType().Name);return 2;}
    }
}
