/*
 * Copyright (C) 1994-1998 T. Teranishi
 * (C) 2007- TeraTerm Project
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/***************************************************************************

CMM2 MMBasic
ZModem.c

ZMODEM SEND and ZMODEM RECEIVE over the serial console

Copyright 2011-2026 Geoff Graham, Peter Mather and Gerry Allardice.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
  be displayed  on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham and Peter Mather.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

// The protocol engine is the Colour Maximite 2 version 8 ZModem.c (from the PicoMite's, which is from
// Tera Term's). Here the console is reached through transfer.c and files through the C library.

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "mmb4l.h"
#include "mmtime.h"
#include "transfer.h"
#include "zmodem.h"

#define ZPAD '*'
#define ZDLE 0x18
#define ZBIN 'A'
#define ZHEX 'B'
#define ZBIN32 'C'
#define XON 0x11

#define ZRQINIT 0
#define ZRINIT 1
#define ZSINIT 2
#define ZACK 3
#define ZFILE 4
#define ZSKIP 5
#define ZNAK 6
#define ZABORT 7
#define ZFIN 8
#define ZRPOS 9
#define ZDATA 10
#define ZEOF 11
#define ZFERR 12

#define ZCBIN 1 // ZFILE: a binary file

#define ZCRCE 'h'
#define ZCRCG 'i'
#define ZCRCQ 'j'
#define ZCRCW 'k'
#define ZRUB0 'l'
#define ZRUB1 'm'

#define ZF0 3 // header byte order: flags count down, position counts up
#define ZP0 0
#define ZP1 1
#define ZP2 2
#define ZP3 3

#define CANFDX 0x01
#define CANFC32 0x20
#define ESCCTL 0x40

// File data is held in RAM and written when the sender pauses for a ZACK (ZCRCQ/ZCRCW) or the RAM is
// full. A computer's console loses nothing during a write: the other end is held back.
#define ZSTAGE (36 * 1024)
#define ZRXBUFLEN 32768
#define ZMAXDATA 1024 // largest data subpacket the spec allows

#define ZT_INIT 3000000 // us between ZRINITs while waiting for a sender
#define ZT_INIT_TRIES 20
#define ZT_DATA 3000000 // us of silence in the middle of data before asking for it again
#define ZT_REPLY 1000000 // us to wait for the answer to a ZACK, ZRPOS or a later ZRINIT: a lost reply costs this
#define ZT_DATA_TRIES 30
#define ZT_FIN 1000000 // us to wait for the sender's "OO"

// Sending: the receiver is asked for a ZACK (ZCRCW) after this much, or after its buffer length if that is
// smaller, so a receiver that has fallen behind or lost data is never more than this far behind.
#define ZTXWINDOW (16 * 1024)

enum
{
    Z_RecvInit = 1,
    Z_RecvInit2,
    Z_RecvData,
    Z_RecvFIN,
    Z_Send,
    Z_End
};

enum
{
    Z_PktGetPAD = 1,
    Z_PktGetDLE,
    Z_PktHdrFrm,
    Z_PktGetBin,
    Z_PktGetHex,
    Z_PktGetHexEOL,
    Z_PktGetData,
    Z_PktGetCRC
};

typedef struct
{
    uint8_t RxHdr[4], TxHdr[4];
    uint8_t RxType, TERM;
    uint8_t PktIn[ZMAXDATA + 8];
    int PktInPtr, PktInCount;
    bool use32, HexLo, Quoted;   // (CRC is a peripheral macro in the STM32 header, so these are not called CRC)
    uint16_t rxcrc;
    uint32_t rxcrc32;
    int ZState, ZPktState, CanCount;
    uint32_t Pos;      // bytes of the current file accepted so far
    uint8_t *stage;    // accepted bytes not yet written to the file
    int stagelen;
    FILE *file;
    bool fileopen;
    const char *target;   // receiving: the file to write
    bool batch;           // receiving: "*" or "dir/*", every file under the sender's name
    int dirlen;           // receiving a batch: the length of the directory in name, before the sender's name
    char name[STRINGSIZE];
    bool gothdr;      // sending: a header from the receiver is in RxType/RxHdr
    bool txcrc32;     // sending: the receiver takes CRC-32
    bool escctl;      // sending: the receiver wants every control character escaped
    uint8_t lastsent; // sending: the last byte out, for the escape of "@ CR"
    uint32_t window;  // sending: bytes between ZACKs
    int files;        // files completed
    int tries;        // timeouts in a row
    uint32_t timeout; // us of silence before ZTimeOut
    uint32_t bytes;   // total bytes received or sent
    char err[ZMODEM_ERR_SIZE];
} zrx_t;

// ---- the platform surface ----

static inline uint64_t ztime(void)
{
    return (uint64_t)(mmtime_now_ns() / 1000);
}

// output is gathered and written when a frame or a header is complete
static uint8_t zout[2 * ZMAXDATA + 64];
static int zoutlen;
static void zputc(int c, int flush)
{
    zout[zoutlen++] = (uint8_t)c;
    if (flush || zoutlen == (int)sizeof(zout))
    {
        transfer_write(zout, zoutlen);
        zoutlen = 0;
    }
}

static void zputc_flush(void)
{
    if (zoutlen)
        transfer_write(zout, zoutlen);
    zoutlen = 0;
}

static uint16_t zcrc16(uint8_t b, uint16_t crc)
{
    crc ^= (uint16_t)b << 8;
    for (int i = 0; i < 8; i++)
        crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
    return crc;
}

// CRC-32 as littlefs's lfs_crc computes it (the reflected 0xEDB88320 polynomial, no pre- or
// post-conditioning: the caller starts at 0xFFFFFFFF and ZMODEM's residue is 0xDEBB20E3)
static uint32_t zcrctab[256];
static void zcrcinit(void)
{
    if (zcrctab[1])
        return;
    for (uint32_t n = 0; n < 256; n++)
    {
        uint32_t c = n;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        zcrctab[n] = c;
    }
}
static inline uint32_t zcrc32(uint8_t b, uint32_t crc)
{
    return zcrctab[(crc ^ b) & 0xFF] ^ (crc >> 8);
}

// next byte from the console, or -1 after timeout_us of silence
static int zgetc(uint32_t timeout_us)
{
    return transfer_getc(timeout_us);
}

// write n bytes to the file; false (and the session failed) on a file error
static bool zfilewrite(zrx_t *z, const uint8_t *buf, unsigned int n);
// read up to n bytes from the file into buf; the count read, or 0 on a file error
static unsigned int zfileread(zrx_t *z, uint8_t *buf, unsigned int n);

// ---- receiving ----

static void zputhex(uint8_t b)
{
    static const char hex[] = "0123456789abcdef";
    zputc(hex[b >> 4], 0);
    zputc(hex[b & 15], 0);
}

static void ZStoHdr(zrx_t *z, uint32_t pos)
{
    z->TxHdr[ZP0] = pos;
    z->TxHdr[ZP1] = pos >> 8;
    z->TxHdr[ZP2] = pos >> 16;
    z->TxHdr[ZP3] = pos >> 24;
}

static uint32_t ZRclHdr(zrx_t *z)
{
    return z->RxHdr[ZP0] | (z->RxHdr[ZP1] << 8) | (z->RxHdr[ZP2] << 16) | ((uint32_t)z->RxHdr[ZP3] << 24);
}

// send a hex header (what a receiver always uses)
static void ZShHdr(zrx_t *z, uint8_t type)
{
    uint16_t crc = zcrc16(type, 0);
    zputc(ZPAD, 0);
    zputc(ZPAD, 0);
    zputc(ZDLE, 0);
    zputc(ZHEX, 0);
    zputhex(type);
    for (int i = 0; i < 4; i++)
    {
        zputhex(z->TxHdr[i]);
        crc = zcrc16(z->TxHdr[i], crc);
    }
    zputhex(crc >> 8);
    zputhex(crc);
    zputc(0x0D, 0);
    if (type == ZFIN || type == ZACK)
        zputc(0x8A, 1);
    else
    {
        zputc(0x8A, 0);
        zputc(XON, 1);
    }
}

static void ZSendRInit(zrx_t *z)
{
    z->Pos = 0;
    ZStoHdr(z, 0);
    z->TxHdr[ZP0] = ZRXBUFLEN & 0xFF; // receive buffer length: lrzsz pauses for a ZACK after this much
    z->TxHdr[ZP1] = ZRXBUFLEN >> 8;
    z->TxHdr[ZF0] = CANFDX | CANFC32;
    ZShHdr(z, ZRINIT);
    z->timeout = z->files ? ZT_REPLY : ZT_INIT; // the first waits for a person to start the sender
}

static void ZSendRPOS(zrx_t *z)
{
    ZStoHdr(z, z->Pos);
    ZShHdr(z, ZRPOS);
    z->timeout = ZT_REPLY;
}

static void ZSendACK(zrx_t *z)
{
    ZStoHdr(z, z->Pos);
    ZShHdr(z, ZACK);
    z->timeout = ZT_REPLY;
}

static void ZSendCancel(void)
{
    for (int i = 0; i < 8; i++)
        zputc(ZDLE, 0);
    for (int i = 0; i < 10; i++)
        zputc(0x08, i == 9);
}

// end the session with an error: the sender is told, the reason is reported when the command returns
static void zfail(zrx_t *z, const char *msg)
{
    if (!*z->err)
        strncpy(z->err, msg, ZMODEM_ERR_SIZE - 1);
    ZSendCancel();
    z->ZState = Z_End;
}

static bool zfilewrite(zrx_t *z, const uint8_t *buf, unsigned int n)
{
    errno = 0;
    if (fwrite(buf, 1, n, z->file) != n || fflush(z->file) != 0)
    {
        zfail(z, strerror(errno));
        return false;
    }
    return true;
}

static unsigned int zfileread(zrx_t *z, uint8_t *buf, unsigned int n)
{
    return (unsigned int)fread(buf, 1, n, z->file);
}

// write the bytes held in RAM to the file (the sender is paused, or has run past the buffer)
static void zflush(zrx_t *z)
{
    if (z->stagelen == 0 || !z->fileopen)
        return;
    int n = z->stagelen;
    z->stagelen = 0;
    zfilewrite(z, z->stage, n);
}

static void zfileclose(zrx_t *z)
{
    z->fileopen = false;
    (void)fclose(z->file);
    z->file = NULL;
}

static void zclose(zrx_t *z)
{
    if (!z->fileopen)
        return;
    zflush(z);
    if (z->ZState == Z_End)
        return;
    z->fileopen = false;
    if (fclose(z->file) != 0)
        zfail(z, strerror(errno));
    z->file = NULL;
}

// ZFILE data: "name\0size mtime ..."; open the file the data will go to
static bool ZParseFile(zrx_t *z)
{
    if (z->ZState != Z_RecvInit && z->ZState != Z_RecvInit2)
        return false;
    z->PktIn[z->PktInPtr] = 0; // for safety
    if (z->files && !z->batch)
        return false; // one file was asked for: skip the rest of a batch
    if (z->batch)
    {
        // the sender's name, without any directory it sent, after the directory asked for
        char *n = (char *)z->PktIn, *p;
        for (p = n; *p; p++)
            if (*p == '/' || *p == '\\')
                n = p + 1;
        if (!*n || !strcmp(n, ".") || !strcmp(n, "..") || z->dirlen + strlen(n) >= STRINGSIZE)
        {
            zfail(z, *n ? "File name too long" : "Invalid file name");
            return false;
        }
        strcpy(z->name + z->dirlen, n);
    }
    else
        strncpy(z->name, z->target, STRINGSIZE - 1);
    z->file = fopen(z->name, "wb");
    if (!z->file)
    {
        zfail(z, strerror(errno));
        return false;
    }
    z->fileopen = true;
    z->stagelen = 0;
    z->Pos = 0;
    ZStoHdr(z, 0);
    z->ZState = Z_RecvData;
    z->timeout = ZT_DATA;
    return true;
}

// a good data subpacket: hold its bytes until the sender pauses
static bool ZWriteData(zrx_t *z)
{
    if (z->ZState != Z_RecvData)
        return false;
    if (z->stagelen + z->PktInPtr > ZSTAGE)
    {
        zflush(z);
        if (z->ZState == Z_End)
            return false;
    }
    memcpy(z->stage + z->stagelen, z->PktIn, z->PktInPtr);
    z->stagelen += z->PktInPtr;
    z->Pos += z->PktInPtr;
    z->bytes += z->PktInPtr;
    ZStoHdr(z, z->Pos);
    z->timeout = ZT_DATA;
    return true;
}

static void ZResetPkt(zrx_t *z)
{
    z->Quoted = false;
    z->rxcrc = 0;
    z->rxcrc32 = 0xFFFFFFFF;
    z->PktInPtr = 0;
    z->PktInCount = 0;
}

// a data subpacket and its CRC have arrived
static void ZCheckData(zrx_t *z)
{
    bool ok;
    if ((z->use32 && z->rxcrc32 != 0xDEBB20E3) || (!z->use32 && z->rxcrc != 0))
    {
        if (z->ZState == Z_RecvData)
            ZSendRPOS(z);
        else if (z->ZState == Z_RecvInit || z->ZState == Z_RecvInit2)
        {
            ZStoHdr(z, 0);
            ZShHdr(z, ZNAK);
        }
        z->ZPktState = Z_PktGetPAD;
        return;
    }
    switch (z->RxType)
    {
    case ZSINIT:
        ok = (z->ZState == Z_RecvInit);
        if (ok)
            z->ZState = Z_RecvInit2;
        break;
    case ZFILE:
        // Sent again because our ZRPOS was lost: asked for from the start once more.
        ok = (z->ZState == Z_RecvData && z->Pos == 0 && z->stagelen == 0) || ZParseFile(z);
        if (!ok && z->ZState != Z_End)
        {
            ZStoHdr(z, 0);
            ZShHdr(z, ZSKIP);
        }
        break;
    case ZDATA:
        ok = ZWriteData(z);
        break;
    default:
        ok = false;
    }
    if (!ok || z->ZState == Z_End)
    {
        z->ZPktState = Z_PktGetPAD;
        return;
    }
    if (z->RxType == ZFILE)
        ZShHdr(z, ZRPOS); // start from 0 (ZParseFile set the position)

    switch (z->TERM)
    {
    case ZCRCG: // more data follows, no reply
        z->ZPktState = Z_PktGetData;
        break;
    case ZCRCQ: // more data follows, the sender waits for a ZACK
        z->ZPktState = Z_PktGetData;
        if (z->RxType != ZFILE)
        {
            zflush(z);
            if (z->ZState != Z_End)
                ZSendACK(z);
        }
        break;
    case ZCRCW: // end of frame, the sender waits for a ZACK
        z->ZPktState = Z_PktGetPAD;
        if (z->RxType != ZFILE)
        {
            zflush(z);
            if (z->ZState != Z_End)
                ZSendACK(z);
        }
        break;
    default: // ZCRCE: end of frame, a header follows
        z->ZPktState = Z_PktGetPAD;
    }
    if (z->ZPktState == Z_PktGetData)
        ZResetPkt(z);
}

// a header has arrived: check its CRC and pick it apart
static bool ZCheckHdr(zrx_t *z)
{
    bool ok;
    if (z->use32)
    {
        uint32_t crc = 0xFFFFFFFF;
        for (int i = 0; i <= 8; i++)
            crc = zcrc32(z->PktIn[i], crc);
        ok = crc == 0xDEBB20E3;
    }
    else
    {
        uint16_t crc = 0;
        for (int i = 0; i <= 6; i++)
            crc = zcrc16(z->PktIn[i], crc);
        ok = crc == 0;
    }
    if (!ok)
    {
        if (z->ZState == Z_RecvInit)
            ZSendRInit(z);
        else if (z->ZState == Z_RecvData)
            ZSendRPOS(z);
    }
    z->RxType = z->PktIn[0];
    for (int i = 1; i <= 4; i++)
        z->RxHdr[i - 1] = z->PktIn[i];
    return ok;
}

static void ZParseHdr(zrx_t *z)
{
    if (z->ZState == Z_Send)
    {
        z->gothdr = true; // the sender acts on it
        return;
    }
    switch (z->RxType)
    {
    case ZRQINIT:
        if (z->ZState == Z_RecvInit)
            ZSendRInit(z);
        break;
    case ZSINIT:
        z->ZPktState = Z_PktGetData;
        break;
    case ZFILE:
        z->ZPktState = Z_PktGetData;
        break;
    case ZDATA:
        if (z->ZState != Z_RecvData)
            break;
        if (z->Pos != ZRclHdr(z))
        {
            ZSendRPOS(z); // not where we are: ask for the data from our position
            return;
        }
        z->ZPktState = Z_PktGetData;
        z->timeout = ZT_DATA;
        break;
    case ZEOF:
        if (z->ZState != Z_RecvData)
            break;
        if (z->Pos != ZRclHdr(z))
            break; // sent before our ZRPOS reached the sender, which is coming back for the data; answering
                   // with another ZRPOS makes it send the data twice (as lrzsz rz, a lost ZRPOS times out)
        zclose(z);
        if (z->ZState == Z_End)
            return;
        z->files++;
        z->ZState = Z_RecvInit;
        ZSendRInit(z); // ready for the next file, or ZFIN
        break;
    case ZFIN:
        zclose(z);
        if (z->ZState == Z_End)
            return;
        z->ZState = Z_RecvFIN;
        ZStoHdr(z, 0);
        ZShHdr(z, ZFIN);
        z->CanCount = 2; // now wait for "OO"
        z->timeout = ZT_FIN;
        break;
    case ZABORT:
    case ZFERR:
        zfail(z, "Cancelled by remote");
        break;
    default:
        break;
    }
    ZResetPkt(z);
}

// one byte from the line through the frame parser
static void ZParse(zrx_t *z, uint8_t b)
{
    if ((b & 0x7F) == 0x11 || (b & 0x7F) == 0x13)
        return; // flow control characters are escaped in data: a bare one is noise
    if (z->ZState == Z_RecvFIN)
    {
        if (b == 'O' && --z->CanCount <= 0)
            z->ZState = Z_End;
        return;
    }
    if (b == ZDLE)
    {
        if (--z->CanCount <= 0)
        {
            if (!*z->err)
                strcpy(z->err, "Cancelled by remote");
            z->ZState = Z_End;
            return;
        }
    }
    else
        z->CanCount = 5;

    switch (z->ZPktState)
    {
    case Z_PktGetPAD:
        if (b == ZPAD)
            z->ZPktState = Z_PktGetDLE;
        break;
    case Z_PktGetDLE:
        if (b == ZDLE)
            z->ZPktState = Z_PktHdrFrm;
        else if (b != ZPAD)
            z->ZPktState = Z_PktGetPAD;
        break;
    case Z_PktHdrFrm:
        switch (b)
        {
        case ZBIN:
            z->use32 = false;
            z->PktInCount = 7;
            z->ZPktState = Z_PktGetBin;
            break;
        case ZHEX:
            z->HexLo = false;
            z->use32 = false;
            z->PktInCount = 7;
            z->ZPktState = Z_PktGetHex;
            break;
        case ZBIN32:
            z->use32 = true;
            z->PktInCount = 9;
            z->ZPktState = Z_PktGetBin;
            break;
        default:
            z->ZPktState = Z_PktGetPAD;
        }
        z->Quoted = false;
        z->PktInPtr = 0;
        break;
    case Z_PktGetBin:
        if (b == ZDLE)
        {
            z->Quoted = true;
            break;
        }
        if (z->Quoted)
        {
            b = (b == ZRUB0) ? 0x7F : (b == ZRUB1) ? 0xFF : b ^ 0x40;
            z->Quoted = false;
        }
        z->PktIn[z->PktInPtr++] = b;
        if (--z->PktInCount == 0)
        {
            z->ZPktState = Z_PktGetPAD;
            if (ZCheckHdr(z))
                ZParseHdr(z);
        }
        break;
    case Z_PktGetHex:
        if (b >= '0' && b <= '9')
            b -= '0';
        else if (b >= 'a' && b <= 'f')
            b -= 'a' - 10;
        else
        {
            z->ZPktState = Z_PktGetPAD;
            break;
        }
        if (z->HexLo)
        {
            z->PktIn[z->PktInPtr++] += b;
            z->HexLo = false;
            if (--z->PktInCount <= 0)
            {
                z->ZPktState = Z_PktGetHexEOL;
                z->PktInCount = 2;
            }
        }
        else
        {
            z->PktIn[z->PktInPtr] = b << 4;
            z->HexLo = true;
        }
        break;
    case Z_PktGetHexEOL:
        if (--z->PktInCount <= 0)
        {
            z->ZPktState = Z_PktGetPAD;
            if (ZCheckHdr(z))
                ZParseHdr(z);
        }
        break;
    case Z_PktGetData:
        if (b == ZDLE)
        {
            z->Quoted = true;
            break;
        }
        if (z->Quoted)
        {
            z->Quoted = false;
            switch (b)
            {
            case ZCRCE:
            case ZCRCG:
            case ZCRCQ:
            case ZCRCW:
                z->TERM = b;
                z->PktInCount = z->use32 ? 4 : 2;
                z->ZPktState = Z_PktGetCRC;
                break;
            case ZRUB0:
                b = 0x7F;
                break;
            case ZRUB1:
                b = 0xFF;
                break;
            default:
                b ^= 0x40;
            }
        }
        if (z->use32)
            z->rxcrc32 = zcrc32(b, z->rxcrc32);
        else
            z->rxcrc = zcrc16(b, z->rxcrc);
        if (z->ZPktState == Z_PktGetData)
        {
            if (z->PktInPtr < ZMAXDATA)
                z->PktIn[z->PktInPtr++] = b;
            else
            {
                // longer than any subpacket: we have lost the frame end, ask again now rather than time out
                z->ZPktState = Z_PktGetPAD;
                if (z->ZState == Z_RecvData)
                    ZSendRPOS(z);
            }
        }
        break;
    case Z_PktGetCRC:
        if (b == ZDLE)
        {
            z->Quoted = true;
            break;
        }
        if (z->Quoted)
        {
            b = (b == ZRUB0) ? 0x7F : (b == ZRUB1) ? 0xFF : b ^ 0x40;
            z->Quoted = false;
        }
        if (z->use32)
            z->rxcrc32 = zcrc32(b, z->rxcrc32);
        else
            z->rxcrc = zcrc16(b, z->rxcrc);
        if (--z->PktInCount <= 0)
            ZCheckData(z);
        break;
    }
}

// nothing arrived for z->timeout: prompt the sender again, or give up
static void ZTimeOut(zrx_t *z)
{
    switch (z->ZState)
    {
    case Z_RecvInit:
        if (++z->tries > ZT_INIT_TRIES)
            zfail(z, "Sender did not respond");
        else
            ZSendRInit(z);
        break;
    case Z_RecvInit2:
        if (++z->tries > ZT_DATA_TRIES)
            zfail(z, "Sender stopped responding");
        else
            ZSendACK(z);
        break;
    case Z_RecvData:
        if (++z->tries > ZT_DATA_TRIES)
            zfail(z, "Sender stopped responding");
        else
            ZSendRPOS(z);
        break;
    case Z_RecvFIN:
        z->ZState = Z_End; // the "OO" is a courtesy
        break;
    }
    z->ZPktState = Z_PktGetPAD;
}

static void zreceive(zrx_t *z)
{
    z->ZState = Z_RecvInit;
    z->ZPktState = Z_PktGetPAD;
    z->CanCount = 5;
    ZResetPkt(z);
    ZSendRInit(z);
    while (z->ZState != Z_End)
    {
        if (SDL_AtomicGet(&MMAbort))
        {
            zfail(z, "Cancelled");
            break;
        }
        int c = zgetc(z->timeout);
        if (c < 0)
        {
            ZTimeOut(z);
            continue;
        }
        z->tries = 0;
        ZParse(z, c);
    }
}

// ---- sending ----

// one byte of a binary header or a data subpacket, escaped as lrzsz does (and every control character if the
// receiver asked for that)
static void zputbin(zrx_t *z, uint8_t b, int flush)
{
    bool esc;
    switch (b)
    {
    case ZDLE:
    case 0x10:
    case 0x11:
    case 0x13:
    case 0x90:
    case 0x91:
    case 0x93:
        esc = true;
        break;
    case 0x0D:
    case 0x8D:
        esc = z->escctl || (z->lastsent & 0x7F) == '@'; // "@ CR" means something to a modem or a telnet server
        break;
    default:
        esc = z->escctl && (b & 0x60) == 0;
    }
    if (esc)
    {
        zputc(ZDLE, 0);
        b ^= 0x40;
    }
    z->lastsent = b;
    zputc(b, flush);
}

static uint32_t ztxcrc(zrx_t *z, uint8_t b, uint32_t crc)
{
    return z->txcrc32 ? zcrc32(b, crc) : zcrc16(b, crc);
}

// the check that ends a binary header or a subpacket: CRC-32 low byte first, CRC-16 high byte first
static void zputcrc(zrx_t *z, uint32_t crc)
{
    if (z->txcrc32)
    {
        crc = ~crc;
        for (int i = 0; i < 4; i++, crc >>= 8)
            zputbin(z, crc, i == 3);
    }
    else
    {
        zputbin(z, crc >> 8, 0);
        zputbin(z, crc, 1);
    }
}

// send a binary header (what a sender uses)
static void ZSbHdr(zrx_t *z, uint8_t type)
{
    uint32_t crc = ztxcrc(z, type, z->txcrc32 ? 0xFFFFFFFF : 0);
    zputc(ZPAD, 0);
    zputc(ZDLE, 0);
    zputc(z->txcrc32 ? ZBIN32 : ZBIN, 0);
    zputbin(z, type, 0);
    for (int i = 0; i < 4; i++)
    {
        zputbin(z, z->TxHdr[i], 0);
        crc = ztxcrc(z, z->TxHdr[i], crc);
    }
    zputcrc(z, crc);
}

// send a data subpacket ending in term
static void ZSdata(zrx_t *z, const uint8_t *buf, int n, uint8_t term)
{
    uint32_t crc = z->txcrc32 ? 0xFFFFFFFF : 0;
    for (int i = 0; i < n; i++)
    {
        zputbin(z, buf[i], 0);
        crc = ztxcrc(z, buf[i], crc);
    }
    zputc(ZDLE, 0);
    zputc(term, 0);
    zputcrc(z, ztxcrc(z, term, crc));
}

// wait up to timeout_us for a header from the receiver: its type, or -1 for none (or the session has ended)
static int zgethdr(zrx_t *z, uint32_t timeout_us)
{
    uint64_t end = ztime() + timeout_us;
    z->gothdr = false;
    while (z->ZState == Z_Send)
    {
        if (SDL_AtomicGet(&MMAbort))
        {
            zfail(z, "Cancelled");
            break;
        }
        uint64_t now = ztime();
        int c = zgetc(now < end ? (uint32_t)(end - now) : 0);
        if (c < 0)
            return -1;
        ZParse(z, c);
        if (z->gothdr)
            return z->RxType;
    }
    return -1;
}

// a header that ends the session from the receiver's side
static bool zrefused(zrx_t *z, int t)
{
    if (t != ZFIN && t != ZABORT && t != ZFERR)
        return false;
    zfail(z, "Receiver cancelled");
    return true;
}

// ZRQINIT until the receiver answers ZRINIT, then take its capabilities
static bool zsendinit(zrx_t *z)
{
    for (z->tries = 0;;)
    {
        ZStoHdr(z, 0);
        ZShHdr(z, ZRQINIT);
        int t = zgethdr(z, ZT_INIT); // the first waits for a person to start the receiver
        if (z->ZState != Z_Send)
            return false;
        if (t == ZRINIT)
            break;
        if (t < 0 && ++z->tries > ZT_INIT_TRIES)
        {
            zfail(z, "Receiver did not respond");
            return false;
        }
    }
    uint32_t rxbuf = z->RxHdr[ZP0] | (z->RxHdr[ZP1] << 8); // 0: it can take any amount
    z->txcrc32 = (z->RxHdr[ZF0] & CANFC32) != 0;
    z->escctl = (z->RxHdr[ZF0] & ESCCTL) != 0;
    z->window = ZTXWINDOW;
    if (!(z->RxHdr[ZF0] & CANFDX)) // it cannot listen while it receives: stop after every subpacket
        z->window = ZMAXDATA;
    else if (rxbuf && rxbuf < z->window)
        z->window = rxbuf;
    return true;
}

// send the open file z->fnbr under the name z->name: false if the session has ended
static bool zsendfile(zrx_t *z)
{
    uint32_t size = 0;
    if (fseek(z->file, 0, SEEK_END) == 0 && ftell(z->file) >= 0)
        size = (uint32_t)ftell(z->file);
    uint8_t info[STRINGSIZE + 32];
    int t;
    // ZFILE: the receiver answers with where to start (ZRPOS), or that it does not want the file (ZSKIP)
    for (z->tries = 0;;)
    {
        ZStoHdr(z, 0);
        z->TxHdr[ZF0] = ZCBIN;
        ZSbHdr(z, ZFILE);
        int n = strlen(z->name) + 1;
        memcpy(info, z->name, n);
        // size, no time (0: the receiver uses its own) and an ordinary file (else lrzsz makes one only its owner reads)
        n += sprintf((char *)info + n, "%lu 0 100644", (unsigned long)size) + 1;
        ZSdata(z, info, n, ZCRCW);
        t = zgethdr(z, ZT_DATA);
        if (z->ZState != Z_Send || zrefused(z, t))
            return false;
        if (t == ZRPOS)
            break;
        if (t == ZSKIP)
            return true;
        if (t < 0 && ++z->tries > ZT_DATA_TRIES)
        {
            zfail(z, "Receiver stopped responding");
            return false;
        }
    }
    uint32_t pos = ZRclHdr(z), start = 0, rpos = ~0u;
    int rposcount = 0;
    bool frame = false; // a ZDATA header has started a frame and data follows it
    for (z->tries = 0;;)
    {
        if (!frame)
        {
            if (pos > size)
                pos = size;
            start = pos;
            if (fseek(z->file, (long)pos, SEEK_SET) != 0)
            {
                zfail(z, "File read failed");
                return false;
            }
            ZStoHdr(z, pos);
            ZSbHdr(z, ZDATA);
            frame = true;
        }
        const uint8_t *data = z->stage;
        unsigned int n = 0;
        if (pos < size)
        {
            n = size - pos < ZMAXDATA ? size - pos : ZMAXDATA;
            n = zfileread(z, z->stage, n);
            if (n == 0)
            {
                zfail(z, "File read failed");
                return false;
            }
        }
        pos += n;
        uint8_t term = pos >= size ? ZCRCE : pos - start >= z->window ? ZCRCW : ZCRCG;
        ZSdata(z, data, n, term);
        if (term == ZCRCE)
        {
            ZStoHdr(z, pos);
            ZSbHdr(z, ZEOF);
        }
        // while streaming, only look for a header (a receiver that loses data says so at once); after a
        // ZCRCW or the ZEOF, wait for the answer
        t = zgethdr(z, term == ZCRCG ? 0 : ZT_DATA);
        while (1)
        {
            if (z->ZState != Z_Send || zrefused(z, t))
                return false;
            if (t == ZRPOS) // the receiver lost data: go back to where it is
            {
                if (ZRclHdr(z) != rpos)
                    rposcount = 0;
                else if (++rposcount > ZT_DATA_TRIES)
                {
                    zfail(z, "Too many errors");
                    return false;
                }
                rpos = pos = ZRclHdr(z);
                frame = false;
                break;
            }
            if (t == ZSKIP)
                return true;
            if (term == ZCRCG)
                break;
            if (t == ZACK && term == ZCRCW) // carry on from where the receiver is
            {
                pos = ZRclHdr(z);
                frame = false;
                z->tries = 0;
                break;
            }
            if (t == ZRINIT && term == ZCRCE) // the file is complete
            {
                z->files++;
                z->bytes += size;
                return true;
            }
            if (t < 0) // no answer: send again from the start of this frame
            {
                if (++z->tries > ZT_DATA_TRIES)
                {
                    zfail(z, "Receiver stopped responding");
                    return false;
                }
                pos = start;
                frame = false;
                break;
            }
            t = zgethdr(z, ZT_DATA); // anything else: keep waiting
        }
    }
}

// ZFIN, the receiver's ZFIN, then "OO"
static void zsendfin(zrx_t *z)
{
    for (z->tries = 0; z->tries < 3; z->tries++)
    {
        ZStoHdr(z, 0);
        ZShHdr(z, ZFIN);
        if (zgethdr(z, ZT_REPLY) == ZFIN || z->ZState != Z_Send)
            break;
    }
    zputc('O', 0);
    zputc('O', 1);
}

bool zmodem_transfer(bool send, const char *path, ZModemResult *result)
{
    memset(result, 0, sizeof(*result));
    zrx_t *z = (zrx_t *)calloc(1, sizeof(zrx_t));
    uint8_t *stage = (uint8_t *)malloc(send ? ZMAXDATA : ZSTAGE);
    if (!z || !stage)
    {
        strcpy(result->error, "Not enough memory");
        free(stage);
        free(z);
        return false;
    }
    z->stage = stage;
    zoutlen = 0;
    zcrcinit();

    // the name without its directory, which is what a receiver is given
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;

    if (send)
    {
        struct stat st;
        errno = 0;
        if (stat(path, &st) == 0 && !S_ISREG(st.st_mode))
            errno = S_ISDIR(st.st_mode) ? EISDIR : EINVAL;
        else
            z->file = fopen(path, "rb");
        if (!z->file)
        {
            snprintf(result->error, sizeof(result->error), "%s", strerror(errno));
            free(stage);
            free(z);
            return false;
        }
        z->fileopen = true;
        snprintf(z->name, sizeof(z->name), "%s", base);
    }
    else
    {
        z->target = path;
        snprintf(z->name, sizeof(z->name), "%s", path);
        // "*", or a directory then "/*": a batch, each file under the name its sender gives it
        int n = strlen(z->name);
        if (n && z->name[n - 1] == '*' && (n == 1 || z->name[n - 2] == '/' || z->name[n - 2] == '\\'))
        {
            z->batch = true;
            z->dirlen = n - 1;
        }
    }

    transfer_begin();
    if (send)
    {
        z->ZState = Z_Send;
        z->ZPktState = Z_PktGetPAD;
        z->CanCount = 5;
        if (zsendinit(z) && zsendfile(z))
            zsendfin(z);
    }
    else
        zreceive(z);
    if (z->fileopen) // the session ended part way through a file: keep what arrived
    {
        if (!send)
            zflush(z);
        zfileclose(z);
    }
    zputc_flush();
    // let the other end finish before anything is printed. After a failure the sender may still be
    // sending, and none of that may reach the prompt as keystrokes: wait for the line to go quiet
    uint64_t quiet = ztime() + 10000000;
    while (zgetc(*z->err ? 500000 : 50000) >= 0 && ztime() < quiet)
        ;
    transfer_end();

    result->files = z->files;
    result->bytes = z->bytes;
    result->batch = z->batch;
    snprintf(result->name, sizeof(result->name), "%s", z->name);
    snprintf(result->error, sizeof(result->error), "%s", z->err);
    free(stage);
    free(z);
    return !*result->error;
}
