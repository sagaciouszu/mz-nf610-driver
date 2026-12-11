#ifndef _NETMD_SECURE_H
#define _NETMD_SECURE_H
#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

/* wire formats (values are the bytes sent in the send-track command) */
#define NETMD_WF_PCM     0
#define NETMD_WF_105KBPS 0x90
#define NETMD_WF_LP2     0x94
#define NETMD_WF_LP4     0xa8

/* disc formats */
#define NETMD_DISCFMT_LP4       0
#define NETMD_DISCFMT_LP2       2
#define NETMD_DISCFMT_SP_MONO   4
#define NETMD_DISCFMT_SP_STEREO 6

/* secure-session return status bytes */
#define NETMD_SEC_ACCEPTED 0x09
#define NETMD_SEC_INTERIM  0x0f

size_t netmd_secure_frame_size(int wireformat);

struct netmd_dev_handle;

/* Full secure-session recording of raw PCM (44.1kHz, 16-bit, byte-swapped
 * internally from WAV little-endian). Returns 0 and sets *track_out. */
#include <stdio.h>

/* Download one track's raw frames to out (device bytes, unmodified).
 * codec_out receives the interim-reply codec byte, len_out its length. */
int netmd_download_track(struct netmd_dev_handle *dev, unsigned int track,
			 FILE *out, unsigned int *codec_out, uint32_t *len_out);

int netmd_record_track(struct netmd_dev_handle *dev, const unsigned char *data,
		       size_t data_len, int channels_mono, const char *title,
		       unsigned int *track_out);
/* as above but with an explicit wireformat; data must already be in
 * device byte order for non-PCM formats */
typedef void (*netmd_progress_fn)(size_t done, size_t total, void *user);

int netmd_record_track_fmt(struct netmd_dev_handle *dev, const unsigned char *data,
			   size_t data_len, int channels_mono, const char *title,
			   unsigned int *track_out, int wireformat,
			   unsigned char discformat);
int netmd_record_track_fmt_cb(struct netmd_dev_handle *dev, const unsigned char *data,
			      size_t data_len, int channels_mono, const char *title,
			      unsigned int *track_out, int wireformat,
			      unsigned char discformat,
			      netmd_progress_fn progress, void *user);

/* secure request framing: [0x00][18 00 08 00 46 f0 03 01 03][cmd][0xff][data] */
int netmd_secure_build_request(unsigned char cmd, const unsigned char *data,
			       size_t data_len, unsigned char *out, size_t outsz);

/* validate a secure reply; on success *payload_off is 12 */
int netmd_secure_parse_response(const unsigned char *rsp, int rsp_len,
				unsigned char cmd, unsigned char expected_status,
				int *payload_off);

/* DES helpers (libgcrypt) */
int netmd_des_ecb_encrypt(const unsigned char key[8], const unsigned char in[8], unsigned char out[8]);
int netmd_des_ecb_decrypt(const unsigned char key[8], const unsigned char in[8], unsigned char out[8]);
int netmd_des_cbc_encrypt(const unsigned char key[8], const unsigned char iv[8], unsigned char *data, size_t len);
int netmd_des_cbc_decrypt(const unsigned char key[8], const unsigned char iv[8], unsigned char *data, size_t len);
int netmd_des3_cbc_encrypt(const unsigned char key[24], const unsigned char iv[8],
			   const unsigned char in[8], unsigned char out[8]);

/* retailmac session-key derivation from the shared root key */
int netmd_secure_session_key(const unsigned char rootkey[16],
			     const unsigned char hostnonce[8],
			     const unsigned char devnonce[8],
			     unsigned char out[8]);

/* EKB send-key-data payload (78 bytes), constants from the reference */
int netmd_secure_build_key_data(unsigned char *out, size_t outsz);

size_t netmd_secure_padded_length(size_t data_len, size_t frame_size);

struct netmd_packetizer;

int netmd_packetizer_create(struct netmd_packetizer **out, size_t data_len,
			    size_t frame_size, const unsigned char kek[8]);
int netmd_packetizer_create_ex(struct netmd_packetizer **out, size_t data_len,
			       size_t frame_size, const unsigned char kek[8],
			       const unsigned char rand_key[8], const unsigned char iv[8]);
void netmd_packetizer_destroy(struct netmd_packetizer *prep);
size_t netmd_packetizer_padded_length(const struct netmd_packetizer *prep);
unsigned int netmd_packetizer_frames(const struct netmd_packetizer *prep);
const unsigned char *netmd_packetizer_key(const struct netmd_packetizer *prep);
const unsigned char *netmd_packetizer_iv(const struct netmd_packetizer *prep);
/* encrypt one packet chunk; len must be a multiple of 8. The IV for the
 * next chunk becomes the last 8 plaintext bytes of this chunk. */
int netmd_packetizer_encrypt(struct netmd_packetizer *prep,
			     const unsigned char *plain, size_t len, unsigned char *out);

struct netmd_wav_info {
	int wireformat;
	int need_byteswap;
	unsigned char discformat;
	int channels_mono;
	size_t data_offset;
	size_t data_len;
};

int netmd_wav_info(const unsigned char *data, size_t len, struct netmd_wav_info *info);

#ifdef __cplusplus
}
#endif
#endif