"""Run desktop UI tests, compile the ES3C40P firmware and validate a merged image."""
from pathlib import Path
import argparse
import hashlib
import os
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
DIST = ROOT / "dist"
SKETCH = ROOT / "firmware" / "BinDesk"
BOARD = ("esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,"
         "USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB")
INDEX = "https://espressif.github.io/arduino-esp32/package_esp32_index.json"


def test_ui():
    out = BUILD / "test"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / ("test_ui.exe" if os.name == "nt" else "test_ui")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra",
                    ROOT / "tests" / "test.cpp", "-o", exe], check=True)
    subprocess.run([exe], cwd=out, check=True)


def check_image(raw):
    if len(raw) < 64 or raw[0] != 0xE9 or struct.unpack_from("<H", raw, 12)[0] != 9:
        raise ValueError("Expected an ESP32-S3 image")
    if raw[23] != 1 or hashlib.sha256(raw[:-32]).digest() != raw[-32:]:
        raise ValueError("ESP image digest mismatch")


def identity():
    import re
    text=(SKETCH/'Version.h').read_text()
    version=re.search(r'BIN_VERSION "([\d.]+)"',text)[1]
    code=int(re.search(r'BIN_RELEASE (\d+)',text)[1])
    major,minor,patch=map(int,version.split('.'))
    if (code!=major*10000+minor*100+patch or max(major,minor,patch)>99):
        raise ValueError("Version.h mismatch")
    return version,code


def sign(app,code):
    from cryptography.hazmat.primitives import serialization,hashes
    from cryptography.hazmat.primitives.asymmetric import ec
    # Offline private key or GitHub repository secret, never copied to output.
    key=os.getenv('BIN_SIGNING_PEM','').strip().encode()
    if os.getenv('BIN_SIGNING_KEY'):
        key=Path(os.environ['BIN_SIGNING_KEY']).read_bytes()
    if key:
        sk=serialization.load_pem_private_key(key,password=None)
    else:
        print('No persistent key configured. One-time release key, require on-screen pairing.')
        sk=ec.generate_private_key(ec.SECP256R1())
    if not isinstance(sk,ec.EllipticCurvePrivateKey) or not isinstance(sk.curve,ec.SECP256R1):
        raise ValueError('Use a P-256 signing key')
    pub=sk.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)
    payload=b'BINDESK-S3P1'+struct.pack('<II',code,len(app))+hashlib.sha256(app).digest()+pub
    sig=sk.sign(payload,ec.ECDSA(hashes.SHA256()))
    if len(payload)!=143 or not 64<=len(sig)<=72:raise ValueError('Malformed signing header')
    return (payload+bytes([len(sig)])+sig).ljust(224,b'\x00')+app


def verify(data,code):
    from cryptography.hazmat.primitives import serialization,hashes
    from cryptography.hazmat.primitives.asymmetric import ec
    if data[:12]!=b'BINDESK-S3P1' or len(data)<1248:raise ValueError('Wrong target')
    ver,n=struct.unpack_from('<II',data,12)
    if ver<code or n!=len(data)-224 or n>0x600000:raise ValueError('Version/size')
    if hashlib.sha256(data[224:]).digest()!=data[20:52]:raise ValueError('Bad digest')
    size=data[143]
    if not 64<=size<=72 or any(data[144+size:224]):raise ValueError('Bad signature length/padding')
    pk=serialization.load_der_public_key(data[52:143])
    if not isinstance(pk,ec.EllipticCurvePublicKey) or not isinstance(pk.curve,ec.SECP256R1):raise ValueError('Bad key')
    pk.verify(data[144:144+size],data[:143],ec.ECDSA(hashes.SHA256()))
    check_image(data[224:])


def package(out):
    from cryptography.exceptions import InvalidSignature
    def part(suffix):
        return (out / ("BinDesk.ino" + suffix + ".bin")).read_bytes()
    merged, app, boot, partitions=map(part,(".merged","",".bootloader",".partitions"))
    check_image(boot)
    check_image(app)
    if len(merged)!=16*1024**2 or not merged.startswith(boot) or merged[0x8000:0x8000+len(partitions)]!=partitions:
        raise ValueError('Unexpected bootloader / partition table')
    entries=[struct.unpack_from('<HBBII',partitions,i) for i in range(0,len(partitions)-31,32)]
    for typ,sub,addr,length in [(1,0,0xe000,0x2000),(0,16,0x10000,0x600000),(0,17,0x610000,0x600000)]:
        if (0x50aa,typ,sub,addr,length) not in entries:raise ValueError('Missing partition')
    end=0x10000+len(app)
    if merged[0x10000:end]!=app or merged[end:].strip(b'\xff') or not merged[0xe000:0x10000].strip(b'\xff'):
        raise ValueError('Unexpected merged image')
    version,code=identity()
    prefix='BinDesk_ES3C40P_v'+version
    ota=sign(app,code)
    verify(ota,code)
    for index in (1,15,18,30,100,143,148,223,224,len(ota)-1):
        altered=bytearray(ota)
        altered[index]^=1
        try:verify(bytes(altered),code)
        except (ValueError,InvalidSignature):continue
        raise ValueError('Accepted a modified package')
    DIST.mkdir(exist_ok=True)
    checks=[]
    for kind,data in [('USB',merged[:end]),('OTA',ota)]:
        file=DIST/(prefix+'_'+kind+'.bin')
        file.write_bytes(data)
        digest=hashlib.sha256(data).hexdigest()
        checks.append(digest+'  '+file.name)
        print(file.name,len(data),digest)
    (DIST/'SHA256.txt').write_text('\n'.join(checks)+'\n',encoding='utf-8')
    code=hashlib.sha256(ota[:143]).hexdigest()[:20].upper()
    (DIST/'CONFIRM.txt').write_text(code+'\n',encoding='utf-8')
    print('On-device confirmation code:',code)
    print('SHA-256 of signing public key:',hashlib.sha256(ota[52:143]).hexdigest())


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    group=parser.add_mutually_exclusive_group()
    for opt in ('test-only','firmware-only','package-only'):group.add_argument('--'+opt,action='store_true')
    args=parser.parse_args()
    if not args.firmware_only and not args.package_only:test_ui()
    if not args.test_only:
        out=BUILD/'esp32s3'
        out.mkdir(parents=True,exist_ok=True)
        if not args.package_only:
            subprocess.run(['arduino-cli','--additional-urls',INDEX,'compile','--fqbn',BOARD,
                            '--build-path',out,'--jobs','5',SKETCH],check=True)
        package(out)
