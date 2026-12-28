"""OpenSL ES and OpenMAX AL interface discovery on Android API 28."""

# Exact 16-byte values read through the exported slots on little-endian ARMv7.
# These are independent of the named UUID fields in the C99 headers.
IDENTIFIERS = {
    'SL_IID_3DCOMMIT': '80ad64350fdddb11199e0002a5d5c51b',
    'SL_IID_3DDOPPLER': '809a5cb4d2dddb1128b00002a5d5c51b',
    'SL_IID_3DGROUPING': 'e044e8ebd2dddb1110b50002a5d5c51b',
    'SL_IID_3DLOCATION': '2080872bd3dddb11018a0002a5d5c51b',
    'SL_IID_3DMACROSCOPIC': 'c0ae8950d3dddb11d39a0002a5d5c51b',
    'SL_IID_3DSOURCE': '007bbc70d3dddb1173a80002a5d5c51b',
    'SL_IID_ANDROIDACOUSTICECHOCANCELLATION': '6014497b4d8de01161bd0002a5d5c51b',
    'SL_IID_ANDROIDAUTOMATICGAINCONTROL': 'e0bf8a0a4c65e01126ba0002a5d5c51b',
    'SL_IID_ANDROIDBUFFERQUEUESOURCE': '60a4c17fc1eedf1106a30002a5d5c51b',
    'SL_IID_ANDROIDCONFIGURATION': 'e0a7f689acbedf115c8b0002a5d5c51b',
    'SL_IID_ANDROIDEFFECT': '60da12aeac99df1156b40002a5d5c51b',
    'SL_IID_ANDROIDEFFECTCAPABILITIES': '606d4f6ae6b5df113bbb0002a5d5c51b',
    'SL_IID_ANDROIDEFFECTSEND': 'c062e47b43bcdf1170860002a5d5c51b',
    'SL_IID_ANDROIDNOISESUPPRESSION': '60b2b458068ee0118eaa0002a5d5c51b',
    'SL_IID_ANDROIDSIMPLEBUFFERQUEUE': '40498e19d7c5df11a6a20002a5d5c51b',
    'SL_IID_AUDIODECODERCAPABILITIES': 'a0a3e53fc6fcdb11ac940002a5d5c51b',
    'SL_IID_AUDIOENCODER': '7aafd5d71c35a641ec941ac95c71822c',
    'SL_IID_AUDIOENCODERCAPABILITIES': '40a3520fd1fcdb1193a90002a5d5c51b',
    'SL_IID_AUDIOIODEVICECAPABILITIES': 'c04d56b2d3dddb1162bd0002a5d5c51b',
    'SL_IID_BASSBOOST': '20f23406d4dddb11fca00002a5d5c51b',
    'SL_IID_BUFFERQUEUE': 'c09cc92bd4dddb11998d0002a5d5c51b',
    'SL_IID_DEVICEVOLUME': '604763e1e2f3db11a99c0002a5d5c51b',
    'SL_IID_DYNAMICINTERFACEMANAGEMENT': '4065936375f7db11c49c0002a5d5c51b',
    'SL_IID_DYNAMICSOURCE': '00c15cc58b03dc1145bb0002a5d5c51b',
    'SL_IID_EFFECTSEND': '00d2e756d4dddb11fbae0002a5d5c51b',
    'SL_IID_ENGINE': '60c2978dd4dddb118f950002a5d5c51b',
    'SL_IID_ENGINECAPABILITIES': 'a0d02083d5dddb11b1a10002a5d5c51b',
    'SL_IID_ENVIRONMENTALREVERB': 'f0d5e5c2bd946347ac9c4e234d06839e',
    'SL_IID_EQUALIZER': '0043ed0bd6dddb11348f0002a5d5c51b',
    'SL_IID_LED': '80cdc12cd6dddb117e800002a5d5c51b',
    'SL_IID_METADATAEXTRACTION': '801f5baad6dddb118eac0002a5d5c51b',
    'SL_IID_METADATATRAVERSAL': 'c06236c4d6dddb11aba70002a5d5c51b',
    'SL_IID_MIDIMESSAGE': '20a8f4ddd6dddb1174b10002a5d5c51b',
    'SL_IID_MIDIMUTESOLO': '80af9e03d7dddb11029a0002a5d5c51b',
    'SL_IID_MIDITEMPO': '0074341fd7dddb11cea70002a5d5c51b',
    'SL_IID_MIDITIME': 'e01da53dd7dddb1170af0002a5d5c51b',
    'SL_IID_MUTESOLO': 'e0eb285ad7dddb1120820002a5d5c51b',
    'SL_IID_NULL': 'ec7871ece1e53244f4a34657e6795210',
    'SL_IID_OBJECT': '60632179d7dddb1116ac0002a5d5c51b',
    'SL_IID_OUTPUTMIX': '600f7597d7dddb11b1920002a5d5c51b',
    'SL_IID_PITCH': '00eee8c7d7dddb112ca40002a5d5c51b',
    'SL_IID_PLAY': 'c0d90befd7dddb1149bf0002a5d5c51b',
    'SL_IID_PLAYBACKRATE': '402a3b2edadddb1149a30002a5d5c51b',
    'SL_IID_PREFETCHSTATUS': '80ee412ad8dddb111fa40002a5d5c51b',
    'SL_IID_PRESETREVERB': '602d3847d8dddb113abf0002a5d5c51b',
    'SL_IID_RATEPITCH': '602eb661dadddb11b89e0002a5d5c51b',
    'SL_IID_RECORD': 'a07a65c5dbdddb11f7820002a5d5c51b',
    'SL_IID_SEEK': 'a03531d4dcdddb1158b40002a5d5c51b',
    'SL_IID_THREADSYNC': '406bacf6dcdddb112ea60002a5d5c51b',
    'SL_IID_VIBRA': '608d9a16dddddb113d920002a5d5c51b',
    'SL_IID_VIRTUALIZER': '002ccc37dddddb1177850002a5d5c51b',
    'SL_IID_VISUALIZATION': 'a0266be4dddddb11fd8a0002a5d5c51b',
    'SL_IID_VOLUME': 'e0ede809dedddb11f6b40002a5d5c51b',
    'XA_IID_ANDROIDBUFFERQUEUESOURCE': '60a4c17fc1eedf1106a30002a5d5c51b',
    'XA_IID_AUDIODECODERCAPABILITIES': 'c00cacde9539dc1172880002a5d5c51b',
    'XA_IID_AUDIOENCODER': '00b9baeb9739dc111f890002a5d5c51b',
    'XA_IID_AUDIOENCODERCAPABILITIES': '00c6fb839839dc116d8f0002a5d5c51b',
    'XA_IID_AUDIOIODEVICECAPABILITIES': '006d272b75f7db1163a90002a5d5c51b',
    'XA_IID_CAMERA': '204db8c700dfdb1187ba0002a5d5c51b',
    'XA_IID_CAMERACAPABILITIES': 'c0b1ca016ae8db11b9a50002a5d5c51b',
    'XA_IID_CONFIGEXTENSION': 'a02ec26d03dfdb11d7be0002a5d5c51b',
    'XA_IID_DEVICEVOLUME': '2040b44b75f7db1103ad0002a5d5c51b',
    'XA_IID_DYNAMICINTERFACEMANAGEMENT': 'c040236e75f7db11da850002a5d5c51b',
    'XA_IID_DYNAMICSOURCE': '80548dc8123adc11a2800002a5d5c51b',
    'XA_IID_ENGINE': '408fc54504dfdb11769e0002a5d5c51b',
    'XA_IID_EQUALIZER': '406dd87a75f7db1177bc0002a5d5c51b',
    'XA_IID_IMAGECONTROLS': 'e0e36df403dfdb11f1920002a5d5c51b',
    'XA_IID_IMAGEDECODERCAPABILITIES': 'a0e733c316e6dc113ea90002a5d5c51b',
    'XA_IID_IMAGEEFFECTS': 'a0bc65b804dfdb11b9ba0002a5d5c51b',
    'XA_IID_IMAGEENCODER': '40f149cd04dfdb1188880002a5d5c51b',
    'XA_IID_IMAGEENCODERCAPABILITIES': '40069fc16fe8db11d2b20002a5d5c51b',
    'XA_IID_LED': '20d934a575f7db11708b0002a5d5c51b',
    'XA_IID_METADATAEXTRACTION': 'a0fdf45d76f7db11c5ab0002a5d5c51b',
    'XA_IID_METADATAINSERTION': '604da14905dfdb1191910002a5d5c51b',
    'XA_IID_METADATATRAVERSAL': 'e0b0ff7376f7db110ea00002a5d5c51b',
    'XA_IID_NULL': 'ec7871ece1e53244f4a34657e6795210',
    'XA_IID_OBJECT': 'a0a5f58276f7db1100970002a5d5c51b',
    'XA_IID_OUTPUTMIX': 'a06f5bb276f7db116bb80002a5d5c51b',
    'XA_IID_PLAY': 'e093c2b976f7db11df800002a5d5c51b',
    'XA_IID_PLAYBACKRATE': '40146fc376f7db1148ac0002a5d5c51b',
    'XA_IID_PREFETCHSTATUS': 'a0c0eacc76f7db119cbb0002a5d5c51b',
    'XA_IID_RADIO': '80ad16b305dfdb11b6b50002a5d5c51b',
    'XA_IID_RDS': 'c0420fb805dfdb11a5920002a5d5c51b',
    'XA_IID_RECORD': 'c08c94d776f7db113b8a0002a5d5c51b',
    'XA_IID_SEEK': '20316aee76f7db1118b50002a5d5c51b',
    'XA_IID_SNAPSHOT': 'c06d1bdb05dfdb11018c0002a5d5c51b',
    'XA_IID_STREAMINFORMATION': 'e08f623a3812de119fad0002a5d5c51b',
    'XA_IID_THREADSYNC': 'a09e59f376f7db11eab30002a5d5c51b',
    'XA_IID_VIBRA': '004c37fe76f7db11f0a80002a5d5c51b',
    'XA_IID_VIDEODECODERCAPABILITIES': '00b28cd116e6dc1101ab0002a5d5c51b',
    'XA_IID_VIDEOENCODER': '60db449406dfdb1111b30002a5d5c51b',
    'XA_IID_VIDEOENCODERCAPABILITIES': '6027ef5a72e8db119f840002a5d5c51b',
    'XA_IID_VIDEOPOSTPROCESSING': '20688b896e7edd11af8c0002a5d5c51b',
    'XA_IID_VOLUME': '20a58b0877f7db11e3a50002a5d5c51b',
}

ENGINE = (
    'SL_IID_OBJECT',
    'SL_IID_DYNAMICINTERFACEMANAGEMENT',
    'SL_IID_ENGINE',
    'XA_IID_ENGINE',
    'SL_IID_ANDROIDEFFECTCAPABILITIES',
    'XA_IID_VIDEODECODERCAPABILITIES',
)


def declarations():
    for header in ('SLES/OpenSLES', 'OMXAL/OpenMAXAL'):
        yield f'#include <{header}.h>'
        yield f'#include <{header}_Android.h>'
    yield '''static unsigned word(const unsigned char *raw) {
        return (unsigned)raw[0] | ((unsigned)raw[1] << 8);
    }'''
    for prefix in ('SL', 'XA'):
        yield '''static int check_@(@InterfaceID const *slot, const char *bytes) {
            const unsigned char *raw = (const unsigned char *)bytes;
            @InterfaceID id = *slot;
            return id && sizeof(*id) == 16 && sizeof(id->node) == 6 &&
                   id->time_low == (word(raw) | (word(raw + 2) << 16)) &&
                   id->time_mid == word(raw + 4) && id->time_hi_and_version == word(raw + 6) &&
                   id->clock_seq == word(raw + 8) && !memcmp(id->node, raw + 10, 6) &&
                   !memcmp(id, raw, 16);
        }'''.replace('@', prefix)


def checks():
    for name, value in IDENTIFIERS.items():
        literal = ''.join(f'\\x{byte:02x}' for byte in bytes.fromhex(value))
        yield name, 'exported UUID fields and bytes', f'ok = check_{name[:2]}(&{name}, "{literal}");'
    for suffix in ('NULL', 'ANDROIDBUFFERQUEUESOURCE'):
        yield 'XA_IID_' + suffix, 'shared identifier with distinct slots', f'''
            ok = (const void *)&XA_IID_{suffix} != (const void *)&SL_IID_{suffix} &&
                 (const void *)XA_IID_{suffix} == (const void *)SL_IID_{suffix};'''
    for prefix in ('SL', 'XA'):
        count = prefix.lower() + 'QueryNumSupportedEngineInterfaces'
        query = prefix.lower() + 'QuerySupportedEngineInterfaces'
        yield count, 'query twice overwrites previous count', f'''
            {prefix}uint32 n = 0, m = 100;
            ok = {count}(&n) == 0 && n == {len(ENGINE)} && {count}(&m) == 0 && m == n;'''
        yield count, 'null count', f'ok = {count}(NULL) == 2;'
        for index, name in enumerate(ENGINE):
            yield query, f'index {index} resolves {name}', f'''
                {prefix}InterfaceID id = NULL, repeated = NULL;
                ok = {query}({index}, &id) == 0 && id && (const void *)id == (const void *){name} &&
                     !memcmp(id, {name}, 16) && {query}({index}, &repeated) == 0 && repeated == id;'''
        for label, index in [('past end', str(len(ENGINE))), ('maximum index', '0xffffffffu')]:
            yield query, label + ' clears identifier', f'''
                {prefix}InterfaceID id = {prefix}_IID_ENGINE;
                ok = {query}({index}, &id) == 2 && id == NULL;'''
        yield query, 'null identifier output', f'ok = {query}(0, NULL) == 2;'
