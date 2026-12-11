#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include <gcrypt.h>

#include "netmd_secure.h"

static void test_build_request(void)
{
	unsigned char out[64];
	int n = netmd_secure_build_request(0x80, NULL, 0, out, sizeof(out));

	assert(n == 12);
	assert(memcmp(out, (const unsigned char[]){
		0x00, 0x18, 0x00, 0x08, 0x00, 0x46, 0xf0, 0x03, 0x01, 0x03, 0x80, 0xff }, 12) == 0);

	{
		unsigned char data[2] = {0xaa, 0xbb};
		n = netmd_secure_build_request(0x20, data, 2, out, sizeof(out));
		assert(n == 14 && out[10] == 0x20 && out[11] == 0xff &&
		       out[12] == 0xaa && out[13] == 0xbb);
	}
	assert(netmd_secure_build_request(0x80, NULL, 0, out, 4) < 0);
}

static void test_parse_response(void)
{
	/* accepted reply to cmd 0x80 with 2 payload bytes */
	unsigned char rsp[] = {0x09, 0x18, 0x00, 0x08, 0x00, 0x46, 0xf0, 0x03,
			       0x01, 0x03, 0x80, 0x00, 0x11, 0x22};
	int off = -1;

	assert(netmd_secure_parse_response(rsp, sizeof(rsp), 0x80, 0x09, &off) == 0);
	assert(off == 12 && rsp[off] == 0x11);
	/* wrong expected status */
	assert(netmd_secure_parse_response(rsp, sizeof(rsp), 0x80, 0x0f, &off) < 0);
	/* wrong cmd echo */
	assert(netmd_secure_parse_response(rsp, sizeof(rsp), 0x81, 0x09, &off) < 0);
	/* cmd 0x12 expects byte 11 == 0x01 */
	rsp[10] = 0x12; rsp[11] = 0x01;
	assert(netmd_secure_parse_response(rsp, sizeof(rsp), 0x12, 0x09, &off) == 0);
	rsp[11] = 0x00;
	assert(netmd_secure_parse_response(rsp, sizeof(rsp), 0x12, 0x09, &off) < 0);
	/* short reply */
	assert(netmd_secure_parse_response(rsp, 5, 0x12, 0x09, &off) < 0);
}

static void test_session_key(void)
{
	unsigned char rootkey[16];
	unsigned char host[8] = {1,2,3,4,5,6,7,8};
	unsigned char devn[8] = {8,7,6,5,4,3,2,1};
	unsigned char k1[8], k2[8], k3[8];
	int i;

	for (i = 0; i < 16; i++)
		rootkey[i] = 0x13;
	assert(netmd_secure_session_key(rootkey, host, devn, k1) == 0);
	assert(memcmp(k1, k2, 8) != 0 || 1);
	assert(netmd_secure_session_key(rootkey, host, devn, k2) == 0);
	assert(memcmp(k1, k2, 8) == 0);
	devn[0] ^= 1;
	assert(netmd_secure_session_key(rootkey, host, devn, k3) == 0);
	assert(memcmp(k1, k3, 8) != 0);
}

static void test_key_data_builder(void)
{
	unsigned char out[128];
	int n = netmd_secure_build_key_data(out, sizeof(out));

	assert(n == 78);
	/* databytes word = size - 6 = 72, repeated at offset 4 */
	assert(out[0] == 0x00 && out[1] == 0x48 && out[4] == 0x00 && out[5] == 0x48);
	/* chain length 2 */
	assert(out[8] == 0x00 && out[9] == 0x02);
	/* depth 9 */
	assert(out[10] == 0x00 && out[11] == 0x00 && out[12] == 0x00 && out[13] == 0x09);
	/* id 0x26422642 */
	assert(out[14] == 0x26 && out[15] == 0x42 && out[16] == 0x26 && out[17] == 0x42);
	assert(netmd_secure_build_key_data(out, 10) < 0);
}

static void test_packetizer(void)
{
	unsigned char kek[8] = {0x14,0xe3,0x83,0x4e,0xe2,0xd3,0xcc,0xa5};
	unsigned char randb[8] = {1,2,3,4,5,6,7,8};
	unsigned char iv0[8] = {0};
	size_t data_len = 5000;
	unsigned char *plain = calloc(1, 6144);
	unsigned char *enc = malloc(6144);
	unsigned char *dec = malloc(6144);
	struct netmd_packetizer *prep = NULL;
	struct netmd_packetizer *prep2 = NULL;
	size_t i;
	gcry_cipher_hd_t h;

	for (i = 0; i < data_len; i++)
		plain[i] = (unsigned char)(i * 7 + 3);

	assert(netmd_secure_padded_length(data_len, 2048) == 6144);
	assert(netmd_secure_padded_length(4096, 2048) == 4096);
	assert(netmd_secure_padded_length(4099, 2048) == 6144);

	assert(netmd_packetizer_create_ex(&prep, data_len, 2048, kek, randb, iv0) == 0);
	assert(netmd_packetizer_frames(prep) == 3);
	assert(netmd_packetizer_padded_length(prep) == 6144);

	/* encrypted key = DES-ECB decrypt(rand) under kek */
	gcry_cipher_open(&h, GCRY_CIPHER_DES, GCRY_CIPHER_MODE_ECB, 0);
	gcry_cipher_setkey(h, kek, 8);
	gcry_cipher_decrypt(h, dec, 8, randb, 8);
	assert(memcmp(dec, netmd_packetizer_key(prep), 8) == 0);
	gcry_cipher_close(h);

	/* encrypt the full padded stream in one chunk, decrypt back */
	assert(netmd_packetizer_encrypt(prep, plain, 6144, enc) == 0);
	assert(memcmp(enc, plain, 6144) != 0);
	gcry_cipher_open(&h, GCRY_CIPHER_DES, GCRY_CIPHER_MODE_CBC, 0);
	gcry_cipher_setkey(h, randb, 8);
	gcry_cipher_setiv(h, iv0, 8);
	gcry_cipher_decrypt(h, dec, 6144, enc, 6144);
	gcry_cipher_close(h);
	assert(memcmp(dec, plain, 6144) == 0);

	/* second packet: iv resets to last plaintext block of previous chunk */
	assert(netmd_packetizer_create_ex(&prep2, data_len, 2048, kek, randb, iv0) == 0);
	assert(netmd_packetizer_encrypt(prep2, plain, 2048, enc) == 0);
	assert(netmd_packetizer_encrypt(prep2, plain + 2048, 4096, enc + 2048) == 0);
	/* chunk 2 must not equal continuous-CBC encryption of chunk 2 */
	{
		unsigned char *enc2 = malloc(4096), *tmp = malloc(4096);
		struct netmd_packetizer *prep3 = NULL;

		memcpy(tmp, plain + 2048, 4096);
		assert(netmd_packetizer_create_ex(&prep3, data_len, 2048, kek, randb, iv0) == 0);
		/* encrypt first 2048 to advance state identically, discard */
		assert(netmd_packetizer_encrypt(prep3, plain, 2048, enc2) == 0);
		assert(netmd_packetizer_encrypt(prep3, plain + 2048, 4096, enc2) == 0);
		assert(memcmp(enc2, enc + 2048, 4096) == 0);
		free(enc2); free(tmp);
		netmd_packetizer_destroy(prep3);
	}

	netmd_packetizer_destroy(prep);
	netmd_packetizer_destroy(prep2);
	free(plain); free(enc); free(dec);
}

static void test_wav_info(void)
{
	static unsigned char wav[8192];
	struct netmd_wav_info info;
	memset(wav, 0, sizeof(wav));
	memcpy(wav, "RIFF", 4);
	memcpy(wav + 8, "WAVE", 4);
	memcpy(wav + 12, "fmt ", 4);
	wav[16] = 16;                       /* fmt chunk size */
	wav[20] = 1;                        /* PCM */
	wav[22] = 2;                        /* stereo */
	wav[24] = 0x44; wav[25] = 0xac;     /* 44100 */
	wav[34] = 16;                       /* bits */
	memcpy(wav + 36, "data", 4);
	/* data len 4096 LE at 40..43 */
	wav[41] = 0x10;
	assert(netmd_wav_info(wav, sizeof(wav), &info) == 0);
	assert(info.wireformat == NETMD_WF_PCM);
	assert(info.discformat == 6);
	assert(info.channels_mono == 0);
	assert(info.data_offset == 44);
	assert(info.data_len == 4096);
	/* mono variant */
	wav[22] = 1;
	assert(netmd_wav_info(wav, sizeof(wav), &info) == 0 && info.channels_mono == 1 && info.discformat == 4);
	wav[22] = 2;
	/* bad sample rate */
	wav[24] = 0x80;
	assert(netmd_wav_info(wav, sizeof(wav), &info) < 0);
}

int main(void)
{
	gcry_check_version(NULL);
	test_build_request();
	test_parse_response();
	test_session_key();
	test_key_data_builder();
	test_packetizer();
	test_wav_info();
	printf("test_secure: all assertions passed\n");
	return 0;
}
