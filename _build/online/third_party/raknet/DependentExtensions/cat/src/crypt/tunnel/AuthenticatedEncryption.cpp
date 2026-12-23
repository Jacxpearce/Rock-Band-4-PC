/*
	Copyright (c) 2009-2010 Christopher A. Taylor.  All rights reserved.

	Redistribution and use in source and binary forms, with or without
	modification, are permitted provided that the following conditions are met:

	* Redistributions of source code must retain the above copyright notice,
	  this list of conditions and the following disclaimer.
	* Redistributions in binary form must reproduce the above copyright notice,
	  this list of conditions and the following disclaimer in the documentation
	  and/or other materials provided with the distribution.
	* Neither the name of LibCat nor the names of its contributors may be used
	  to endorse or promote products derived from this software without
	  specific prior written permission.

	THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
	AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
	IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
	ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
	LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
	CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
	SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
	INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
	CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
	ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
	POSSIBILITY OF SUCH DAMAGE.
*/

#include <cat/crypt/tunnel/AuthenticatedEncryption.hpp>
#include <cat/port/EndianNeutral.hpp>
#include <cat/crypt/SecureCompare.hpp>
#include <cat/crypt/tunnel/KeyAgreement.hpp>
#include <cat/math/BitMath.hpp>
using namespace cat;

// RB4PC: AES and SHA-256 are the operating system's.
#if !defined(_WIN32)
#error "AuthenticatedEncryption: AES-128-CBC and HMAC-SHA256 are only written for Windows (bcrypt) yet"
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

// Opened once and kept; null if Windows refuses, and then nothing is encrypted or accepted.
static BCRYPT_ALG_HANDLE OpenAlgorithm(const wchar_t *name, bool cbc, ULONG flags)
{
	BCRYPT_ALG_HANDLE algorithm = 0;
	if (BCryptOpenAlgorithmProvider(&algorithm, name, 0, flags) < 0) return 0;
	if (cbc && BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)), sizeof(BCRYPT_CHAIN_MODE_CBC), 0) < 0)
	{
		BCryptCloseAlgorithmProvider(algorithm, 0);
		return 0;
	}
	return algorithm;
}

// HMAC-SHA256(key, iv || message)
static bool MessageMAC(const u8 *key, u64 iv, const u8 *message, u32 message_bytes, u8 *mac)
{
	static const BCRYPT_ALG_HANDLE hmac_sha256 = OpenAlgorithm(BCRYPT_SHA256_ALGORITHM, false, BCRYPT_ALG_HANDLE_HMAC_FLAG);
	u64 iv_neutral = getLE(iv);
	BCRYPT_HASH_HANDLE hash = 0;
	if (!hmac_sha256 || BCryptCreateHash(hmac_sha256, &hash, 0, 0, const_cast<u8*>(key), 32, 0) < 0) return false;
	const bool done =
		BCryptHashData(hash, reinterpret_cast<u8*>(&iv_neutral), sizeof(iv_neutral), 0) >= 0 &&
		BCryptHashData(hash, const_cast<u8*>(message), message_bytes, 0) >= 0 &&
		BCryptFinishHash(hash, mac, AuthenticatedEncryption::MAC_BYTES, 0) >= 0;
	BCryptDestroyHash(hash);
	return done;
}

// AES-128-CBC with PKCS#7 padding, in place. Sets bytes to the size of the result.
static bool CryptCBC(bool encrypt, const u8 *key, u64 iv, u8 *buffer, u32 buffer_bytes, u32 &bytes)
{
	u8 block[AuthenticatedEncryption::BLOCK_BYTES] = {0};
	u64 iv_neutral = getLE(iv);
	memcpy(block + 8, &iv_neutral, sizeof(iv_neutral));

	static const BCRYPT_ALG_HANDLE aes_cbc = OpenAlgorithm(BCRYPT_AES_ALGORITHM, true, 0);
	BCRYPT_KEY_HANDLE handle = 0;
	if (!aes_cbc || BCryptGenerateSymmetricKey(aes_cbc, &handle, 0, 0, const_cast<u8*>(key), 16, 0) < 0) return false;
	ULONG out_bytes = 0;
	const NTSTATUS status = encrypt
		? BCryptEncrypt(handle, buffer, bytes, 0, block, sizeof(block), buffer, buffer_bytes, &out_bytes, BCRYPT_BLOCK_PADDING)
		: BCryptDecrypt(handle, buffer, bytes, 0, block, sizeof(block), buffer, buffer_bytes, &out_bytes, BCRYPT_BLOCK_PADDING);
	BCryptDestroyKey(handle);
	if (status < 0) return false;
	bytes = out_bytes;
	return true;
}

bool AuthenticatedEncryption::SetKey(int KeyBytes, Skein *key, bool is_initiator, const char *key_name)
{
	_accept_out_of_order = true;
    _is_initiator = is_initiator;
	CAT_OBJCLR(iv_bitmap);

	// Add key name:

	if (!key_hash.SetKey(key)) return false;
	if (!key_hash.BeginKDF()) return false;
	key_hash.CrunchString(key_name);
    key_hash.End();

    Skein kdf;

	// MAC keys:

    if (!kdf.SetKey(&key_hash)) return false;
    if (!kdf.BeginKDF()) return false;
    kdf.CrunchString(is_initiator ? "dsound.dll" : "opengl32.dll");
    kdf.End();
    kdf.Generate(local_mac_key, sizeof(local_mac_key));

    if (!kdf.SetKey(&key_hash)) return false;
    if (!kdf.BeginKDF()) return false;
    kdf.CrunchString(is_initiator ? "opengl32.dll" : "dsound.dll");
    kdf.End();
    kdf.Generate(remote_mac_key, sizeof(remote_mac_key));

	// Encryption key, the same for both directions:

    if (!kdf.SetKey(&key_hash)) return false;
    if (!kdf.BeginKDF()) return false;
    kdf.CrunchString("OpenProcessToken");
    kdf.End();
    kdf.Generate(cipher_key, sizeof(cipher_key));

	// Random IVs:

	if (!kdf.SetKey(&key_hash)) return false;
	if (!kdf.BeginKDF()) return false;
	kdf.CrunchString(is_initiator ? "RichEd20.Dll" : "KERNEL32.DLL");
	kdf.End();
	kdf.Generate(&local_iv, sizeof(local_iv));
	local_iv = getLE(local_iv);

#ifdef CAT_AUDIT
	printf("AUDIT: local_iv ");
	for (int ii = 0; ii < sizeof(local_iv); ++ii)
	{
		printf("%02x", ((cat::u8*)(&local_iv))[ii]);
	}
	printf("\n");
#endif

	if (!kdf.SetKey(&key_hash)) return false;
	if (!kdf.BeginKDF()) return false;
	kdf.CrunchString(is_initiator ? "KERNEL32.DLL" : "RichEd20.Dll");
	kdf.End();
	kdf.Generate(&remote_iv, sizeof(remote_iv));
	remote_iv = getLE(remote_iv);

#ifdef CAT_AUDIT
	printf("AUDIT: remote_iv ");
	for (int ii = 0; ii < sizeof(remote_iv); ++ii)
	{
		printf("%02x", ((cat::u8*)(&remote_iv))[ii]);
	}
	printf("\n");
#endif

	return true;
}

bool AuthenticatedEncryption::GenerateProof(u8 *local_proof, int proof_bytes)
{
    Skein mac;

    if (!mac.SetKey(&key_hash) || !mac.BeginMAC()) return false;
    mac.CrunchString(_is_initiator ? "ddraw.dll" : "shfolder.dll");
    mac.End();

    mac.Generate(local_proof, proof_bytes);

    return true;
}

bool AuthenticatedEncryption::ValidateProof(const u8 *remote_proof, int proof_bytes)
{
    if (proof_bytes > KeyAgreementCommon::MAX_BYTES) return false;

    Skein mac;

    if (!mac.SetKey(&key_hash) || !mac.BeginMAC()) return false;
    mac.CrunchString(_is_initiator ? "shfolder.dll" : "ddraw.dll");
    mac.End();

    u8 expected[KeyAgreementCommon::MAX_BYTES];
    mac.Generate(expected, proof_bytes);

    return SecureEqual(expected, remote_proof, proof_bytes);
}





bool AuthenticatedEncryption::IsValidIV(u64 iv)
{
    // Check how far in the past this IV is
    int delta = (int)(remote_iv - iv);

    // If it is in the past,
    if (delta >= 0)
    {
		// Check if we do not accept out of order messages
		if (!_accept_out_of_order) return false;

        // Check if we have kept a record for this IV
        if (delta >= BITMAP_BITS) return false;

        u64 *map = &iv_bitmap[delta >> 6];
        u64 mask = (u64)1 << (delta & 63);

        // If it was seen, abort
        if (*map & mask) return false;
    }

    return true;
}

void AuthenticatedEncryption::AcceptIV(u64 iv)
{
    // Check how far in the past/future this IV is
    int delta = (int)(iv - remote_iv);

    // If it is in the future,
    if (delta > 0)
    {
        // If it would shift out everything we have seen,
        if (delta >= BITMAP_BITS)
        {
            // Set low bit to 1 and all other bits to 0
            iv_bitmap[0] = 1;
            CAT_CLR(&iv_bitmap[1], sizeof(iv_bitmap) - sizeof(u64));
        }
        else
        {
            int word_shift = delta >> 6;
            int bit_shift = delta & 63;

            // Shift replay window
            u64 last = iv_bitmap[BITMAP_WORDS - 1 - word_shift];
            for (int ii = BITMAP_WORDS - 1; ii >= word_shift + 1; --ii)
            {
                u64 x = iv_bitmap[ii - word_shift - 1];
                iv_bitmap[ii] = (last << bit_shift) | (x >> (64-bit_shift));
                last = x;
            }
            iv_bitmap[word_shift] = last << bit_shift;

            // Zero the words we skipped
            for (int ii = 0; ii < word_shift; ++ii)
                iv_bitmap[ii] = 0;

            // Set low bit for this IV
            iv_bitmap[0] |= 1;
        }

        // Only update the IV if the MAC was valid and the new IV is in the future
        remote_iv = iv;
    }
    else // Process an out-of-order packet
    {
        delta = -delta;

        // Set the bit in the bitmap for this IV
        iv_bitmap[delta >> 6] |= (u64)1 << (delta & 63);
    }
}




// Decrypt a packet from the remote host
bool AuthenticatedEncryption::Decrypt(u8 *buffer, u32 &buf_bytes)
{
    // The message may be empty, the padding never is
    if (buf_bytes < (u32)(MAC_BYTES + BLOCK_BYTES + IV_BYTES)) return false;

	u32 cipher_bytes = buf_bytes - IV_BYTES;
	if (cipher_bytes % BLOCK_BYTES) return false;

    const u8 *sent_iv = buffer + cipher_bytes;
    // buffer: encrypted { message || MAC(32 bytes) || padding } || truncated IV(3 bytes)

    // De-obfuscate the truncated IV
    u32 fuzz;
    memcpy(&fuzz, buffer + cipher_bytes - MAC_BYTES, sizeof(fuzz));
    u32 trunc_iv = ((u32)sent_iv[2] << 16) | ((u32)sent_iv[1] << 8) | (u32)sent_iv[0];
	trunc_iv = IV_MASK & (trunc_iv ^ getLE(fuzz) ^ IV_FUZZ);

#ifdef CAT_AUDIT
	printf("AUDIT: Decrypting message with De-Obfuscated IV ");
	for (int ii = 0; ii < 4; ++ii)
	{
		printf("%02x", ((cat::u8*)(&trunc_iv))[ii]);
	}
	printf("\n");
#endif

    // Reconstruct the original, full IV
    u64 iv = ReconstructCounter<IV_BITS>(remote_iv, trunc_iv);

#ifdef CAT_AUDIT
	printf("AUDIT: Decrypting message with Reconstructed IV ");
	for (int ii = 0; ii < 8; ++ii)
	{
		printf("%02x", ((cat::u8*)(&iv))[ii]);
	}
	printf("\n");
#endif

    if (!IsValidIV(iv))
	{
#ifdef CAT_AUDIT
		printf("AUDIT: Not valid IV!\n");
#endif
		return false;
	}

#ifdef CAT_AUDIT
	printf("AUDIT: Valid IV!\n");
#endif

    // Decrypt the message and the MAC
	u32 plain_bytes = cipher_bytes;
	if (!CryptCBC(false, cipher_key, iv, buffer, cipher_bytes, plain_bytes)) return false;
	if (plain_bytes < (u32)MAC_BYTES) return false;
	u32 msg_bytes = plain_bytes - MAC_BYTES;
	const u8 *received = buffer + msg_bytes;

    // Generate the expected MAC given the decrypted message and full IV
    u8 expected[MAC_BYTES];
	if (!MessageMAC(remote_mac_key, iv, buffer, msg_bytes, expected)) return false;

#ifdef CAT_AUDIT
	printf("AUDIT: Decrypted message MAC ");
	for (int ii = 0; ii < MAC_BYTES; ++ii)
	{
		printf("%02x", (cat::u8)expected[ii]);
	}
	printf("\n");

	printf("AUDIT: Received message MAC ");
	for (int ii = 0; ii < MAC_BYTES; ++ii)
	{
		printf("%02x", (cat::u8)received[ii]);
	}
	printf("\n");
#endif

    // Validate the MAC
    if (!SecureEqual(expected, received, MAC_BYTES))
	{
#ifdef CAT_AUDIT
		printf("AUDIT: MAC invalid!\n");
#endif
        return false;
	}

#ifdef CAT_AUDIT
	printf("AUDIT: MAC valid!  Message successfully decrypted!\n");
#endif

    AcceptIV(iv);

	// Return the number of message bytes in buf_bytes
	buf_bytes = msg_bytes;
    return true;
}

// Encrypt a packet to send to the remote host
bool AuthenticatedEncryption::Encrypt(u8 *buffer, u32 buffer_bytes, u32 &msg_bytes)
{
	if (msg_bytes + OVERHEAD_BYTES > buffer_bytes) return false;

    u8 *overhead = buffer + msg_bytes;

	// Outgoing IV increments by one each time, and starts one ahead of remotely generated IV
	u64 iv = ++local_iv;

#ifdef CAT_AUDIT
	printf("AUDIT: Encrypting message with IV ");
	for (int ii = 0; ii < 8; ++ii)
	{
		printf("%02x", ((cat::u8*)(&iv))[ii]);
	}
	printf("\n");
#endif

    // Generate a MAC for the message and full IV
	if (!MessageMAC(local_mac_key, iv, buffer, msg_bytes, overhead)) return false;

#ifdef CAT_AUDIT
	printf("AUDIT: Encrypting message with MAC ");
	for (int ii = 0; ii < MAC_BYTES; ++ii)
	{
		printf("%02x", (cat::u8)overhead[ii]);
	}
	printf("\n");
#endif

    // Encrypt the message and MAC
	u32 cipher_bytes = msg_bytes + MAC_BYTES;
	if (!CryptCBC(true, cipher_key, iv, buffer, buffer_bytes - IV_BYTES, cipher_bytes)) return false;

    // Obfuscate the truncated IV
    u32 fuzz;
    memcpy(&fuzz, buffer + cipher_bytes - MAC_BYTES, sizeof(fuzz));
    u32 trunc_iv = IV_MASK & ((u32)iv ^ getLE(fuzz) ^ IV_FUZZ);

    u8 *sent_iv = buffer + cipher_bytes;
    sent_iv[0] = (u8)trunc_iv;
    sent_iv[1] = (u8)(trunc_iv >> 8);
    sent_iv[2] = (u8)(trunc_iv >> 16);

#ifdef CAT_AUDIT
	printf("AUDIT: Encrypting message with Obfuscated IV ");
	for (int ii = 0; ii < 4; ++ii)
	{
		printf("%02x", ((cat::u8*)(&trunc_iv))[ii]);
	}
	printf("\n");
#endif

	// Return the number of ciphertext bytes in msg_bytes
	msg_bytes = cipher_bytes + IV_BYTES;
	return true;
}
