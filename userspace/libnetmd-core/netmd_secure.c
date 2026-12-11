#include <string.h>
#include <stdlib.h>

#include <gcrypt.h>

#include "netmd_secure.h"

static const unsigned char secure_header[] = {
	0x18, 0x00, 0x08, 0x00, 0x46, 0xf0, 0x03, 0x01, 0x03 };

/* EKB constants from the reference netmdcli upload implementation */
static const unsigned char ekb_chain[32] = {
	0x25, 0x45, 0x06, 0x4d, 0xea, 0xca, 0x14, 0xf9,
	0x96, 0xbd, 0xc8, 0xa4, 0x06, 0xc2, 0x2b, 0x81,
	0x49, 0xba, 0xf0, 0xdf, 0x26, 0x9d, 0xb7, 0x1d,
	0x49, 0xba, 0xf0, 0xdf, 0x26, 0x9d, 0xb7, 0x1d };
static const unsigned char ekb_signature[24] = {
	0xe8, 0xef, 0x73, 0x45, 0x8d, 0x5b, 0x8b, 0xf8,
	0xe8, 0xef, 0x73, 0x45, 0x8d, 0x5b, 0x8b, 0xf8,
	0x38, 0x5b, 0x49, 0x36, 0x7b, 0x42, 0x0c, 0x58 };

size_t netmd_secure_frame_size(int wireformat)
{
	switch (wireformat) {
	case NETMD_WF_PCM: return 2048;
	case NETMD_WF_LP2: return 192;
	case NETMD_WF_105KBPS: return 152;
	case NETMD_WF_LP4: return 96;
	default: return 0;
	}
}

int netmd_secure_build_request(unsigned char cmd, const unsigned char *data,
			       size_t data_len, unsigned char *out, size_t outsz)
{
	size_t need = 1 + sizeof(secure_header) + 2 + data_len;

	if (!out || outsz < need)
		return -1;
	out[0] = 0x00;
	memcpy(out + 1, secure_header, sizeof(secure_header));
	out[10] = cmd;
	out[11] = 0xff;
	if (data_len)
		memcpy(out + 12, data, data_len);
	return (int)need;
}

int netmd_secure_parse_response(const unsigned char *rsp, int rsp_len,
				unsigned char cmd, unsigned char expected_status,
				int *payload_off)
{
	if (!rsp || rsp_len < 12)
		return -1;
	if (rsp[0] != expected_status)
		return -1;
	if (memcmp(rsp + 1, secure_header, sizeof(secure_header)) != 0)
		return -1;
	if (rsp[10] != cmd)
		return -1;
	if (rsp[11] != (cmd == 0x12 ? 0x01 : 0x00))
		return -1;
	if (payload_off)
		*payload_off = 12;
	return 0;
}

static int des_run(int algo, int mode, const unsigned char *key, size_t keylen,
		   const unsigned char *iv, unsigned char *data, size_t len, int decrypt)
{
	gcry_cipher_hd_t hd;
	gcry_error_t err;

	gcry_check_version(NULL);
	err = gcry_cipher_open(&hd, algo, mode, 0);
	if (err)
		return -1;
	err = gcry_cipher_setkey(hd, key, keylen);
	if (!err && iv)
		err = gcry_cipher_setiv(hd, iv, 8);
	if (!err)
		err = decrypt ? gcry_cipher_decrypt(hd, data, len, NULL, 0)
			      : gcry_cipher_encrypt(hd, data, len, NULL, 0);
	gcry_cipher_close(hd);
	return err ? -1 : 0;
}

int netmd_des_ecb_encrypt(const unsigned char key[8], const unsigned char in[8], unsigned char out[8])
{
	memcpy(out, in, 8);
	return des_run(GCRY_CIPHER_DES, GCRY_CIPHER_MODE_ECB, key, 8, NULL, out, 8, 0);
}

int netmd_des_ecb_decrypt(const unsigned char key[8], const unsigned char in[8], unsigned char out[8])
{
	memcpy(out, in, 8);
	return des_run(GCRY_CIPHER_DES, GCRY_CIPHER_MODE_ECB, key, 8, NULL, out, 8, 1);
}

int netmd_des_cbc_encrypt(const unsigned char key[8], const unsigned char iv[8], unsigned char *data, size_t len)
{
	return des_run(GCRY_CIPHER_DES, GCRY_CIPHER_MODE_CBC, key, 8, iv, data, len, 0);
}

int netmd_des_cbc_decrypt(const unsigned char key[8], const unsigned char iv[8], unsigned char *data, size_t len)
{
	return des_run(GCRY_CIPHER_DES, GCRY_CIPHER_MODE_CBC, key, 8, iv, data, len, 1);
}

int netmd_des3_cbc_encrypt(const unsigned char key[24], const unsigned char iv[8],
			   const unsigned char in[8], unsigned char out[8])
{
	memcpy(out, in, 8);
	return des_run(GCRY_CIPHER_3DES, GCRY_CIPHER_MODE_CBC, key, 24, iv, out, 8, 0);
}

int netmd_secure_session_key(const unsigned char rootkey[16],
			     const unsigned char hostnonce[8],
			     const unsigned char devnonce[8],
			     unsigned char out[8])
{
	unsigned char iv[8] = {0};
	unsigned char des3_key[24];

	if (!rootkey || !hostnonce || !devnonce || !out)
		return -1;
	/* iv = DES_encrypt(rootkey[0..8], hostnonce) */
	if (netmd_des_ecb_encrypt(rootkey, hostnonce, iv) < 0)
		return -1;
	memcpy(des3_key, rootkey, 16);
	memcpy(des3_key + 16, rootkey, 8);
	return netmd_des3_cbc_encrypt(des3_key, iv, devnonce, out);
}

static void put_word(unsigned char **buf, unsigned int value)
{
	(*buf)[0] = (value >> 8) & 0xff;
	(*buf)[1] = value & 0xff;
	*buf += 2;
}

static void put_dword(unsigned char **buf, uint32_t value)
{
	(*buf)[0] = (value >> 24) & 0xff;
	(*buf)[1] = (value >> 16) & 0xff;
	(*buf)[2] = (value >> 8) & 0xff;
	(*buf)[3] = value & 0xff;
	*buf += 4;
}

int netmd_secure_build_key_data(unsigned char *out, size_t outsz)
{
	const unsigned int chain_length = 2;
	const size_t size = 22 + chain_length * 16 + 24;
	unsigned char *buf = out;

	if (!out || outsz < size)
		return -1;
	put_word(&buf, (unsigned int)(size - 6));
	put_word(&buf, 0);
	put_word(&buf, (unsigned int)(size - 6));
	put_word(&buf, 0);
	put_word(&buf, chain_length);
	put_dword(&buf, 9);		/* key depth */
	put_dword(&buf, 0x26422642);	/* key id */
	put_dword(&buf, 0);
	memcpy(buf, ekb_chain, sizeof(ekb_chain));
	buf += sizeof(ekb_chain);
	memcpy(buf, ekb_signature, sizeof(ekb_signature));
	return (int)size;
}

size_t netmd_secure_padded_length(size_t data_len, size_t frame_size)
{
	size_t packet_data_length = data_len;
	int padding = 0;

	if (frame_size == 0)
		return 0;
	if (packet_data_length % 8) {
		padding = (int)(8 - (packet_data_length % 8));
		packet_data_length += (size_t)padding;
	}
	if ((data_len % frame_size) != 0 || padding != 0) {
		int pad2 = (int)frame_size - (int)(data_len % frame_size) - padding;

		if (pad2 < 0)
			pad2 += (int)frame_size;
		packet_data_length += (size_t)pad2;
	}
	return packet_data_length;
}

struct netmd_packetizer {
	gcry_cipher_hd_t hd;
	unsigned char rand_key[8];
	unsigned char enc_key[8];
	unsigned char iv[8];
	size_t padded_len;
	size_t frame_size;
};

int netmd_packetizer_create_ex(struct netmd_packetizer **out, size_t data_len,
			       size_t frame_size, const unsigned char kek[8],
			       const unsigned char rand_key[8], const unsigned char iv[8])
{
	struct netmd_packetizer *prep;
	gcry_error_t err;

	if (!out || !kek || !rand_key || !iv || frame_size == 0)
		return -1;
	*out = NULL;
	prep = calloc(1, sizeof(*prep));
	if (!prep)
		return -1;
	memcpy(prep->rand_key, rand_key, 8);
	memcpy(prep->iv, iv, 8);
	/* encrypted key: DES-ECB decrypt of the random key under kek */
	if (netmd_des_ecb_decrypt(kek, rand_key, prep->enc_key) < 0) {
		free(prep);
		return -1;
	}
	gcry_check_version(NULL);
	err = gcry_cipher_open(&prep->hd, GCRY_CIPHER_DES, GCRY_CIPHER_MODE_CBC, 0);
	if (err || gcry_cipher_setkey(prep->hd, rand_key, 8)) {
		if (prep->hd)
			gcry_cipher_close(prep->hd);
		free(prep);
		return -1;
	}
	prep->frame_size = frame_size;
	prep->padded_len = netmd_secure_padded_length(data_len, frame_size);
	*out = prep;
	return 0;
}

int netmd_packetizer_create(struct netmd_packetizer **out, size_t data_len,
			    size_t frame_size, const unsigned char kek[8])
{
	unsigned char rand_key[8], iv[8];

	gcry_check_version(NULL);
	gcry_randomize(rand_key, sizeof(rand_key), GCRY_STRONG_RANDOM);
	gcry_create_nonce(iv, sizeof(iv));
	return netmd_packetizer_create_ex(out, data_len, frame_size, kek, rand_key, iv);
}

void netmd_packetizer_destroy(struct netmd_packetizer *prep)
{
	if (!prep)
		return;
	if (prep->hd)
		gcry_cipher_close(prep->hd);
	free(prep);
}

size_t netmd_packetizer_padded_length(const struct netmd_packetizer *prep)
{
	return prep ? prep->padded_len : 0;
}

unsigned int netmd_packetizer_frames(const struct netmd_packetizer *prep)
{
	if (!prep || prep->frame_size == 0)
		return 0;
	return (unsigned int)(prep->padded_len / prep->frame_size);
}

const unsigned char *netmd_packetizer_key(const struct netmd_packetizer *prep)
{
	return prep ? prep->enc_key : NULL;
}

const unsigned char *netmd_packetizer_iv(const struct netmd_packetizer *prep)
{
	return prep ? prep->iv : NULL;
}

int netmd_packetizer_encrypt(struct netmd_packetizer *prep,
			     const unsigned char *plain, size_t len, unsigned char *out)
{
	gcry_error_t err;

	if (!prep || !plain || !out || len == 0 || len % 8 != 0)
		return -1;
	err = gcry_cipher_setiv(prep->hd, prep->iv, 8);
	if (err)
		return -1;
	memcpy(out, plain, len);
	err = gcry_cipher_encrypt(prep->hd, out, len, NULL, 0);
	if (err)
		return -1;
	/* next packet's IV is this packet's last plaintext block */
	memcpy(prep->iv, plain + len - 8, 8);
	return 0;
}

static unsigned int le16(const unsigned char *p)
{
	return p[0] | (p[1] << 8);
}

static uint32_t le32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int netmd_wav_info(const unsigned char *data, size_t len, struct netmd_wav_info *info)
{
	size_t headersize, pos;
	unsigned int tag, block;

	if (!data || !info || len < 44)
		return -1;
	memset(info, 0, sizeof(*info));
	if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0 ||
	    memcmp(data + 12, "fmt ", 4) != 0)
		return -1;
	if (le32(data + 24) != 44100)
		return -1;

	tag = le16(data + 20);
	if (tag == 1) {		/* PCM */
		int channels = (int)le16(data + 22);

		if (le16(data + 34) != 16 || (channels != 1 && channels != 2))
			return -1;
		info->wireformat = NETMD_WF_PCM;
		info->need_byteswap = 1;
		info->channels_mono = channels == 1;
		info->discformat = channels == 2 ? NETMD_DISCFMT_SP_STEREO
						 : NETMD_DISCFMT_SP_MONO;
	} else if (tag == 0x270) {	/* ATRAC3, frames already encoded */
		block = le16(data + 32);
		if (block == 192) {
			info->wireformat = NETMD_WF_LP2;
			info->discformat = NETMD_DISCFMT_LP2;
		} else if (block == 96) {
			info->wireformat = NETMD_WF_LP4;
			info->discformat = NETMD_DISCFMT_LP4;
		} else {
			return -1;
		}
	} else {
		return -1;
	}

	headersize = 20 + le32(data + 16);
	for (pos = headersize; pos + 8 <= len; pos += 2) {
		if (memcmp(data + pos, "data", 4) == 0) {
			size_t dlen = le32(data + pos + 4);

			if (pos + 8 + dlen > len)
				dlen = len - (pos + 8);
			info->data_offset = pos + 8;
			info->data_len = dlen;
			return 0;
		}
	}
	return -1;
}
