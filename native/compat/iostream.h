/* Gli stream classici di Visual C++ 6 (<iostream.h>, <fstream.h>,
 * <strstrea.h>), ridotti a ciò che usano ButeMgr, CryptMgr e il gioco. Tutto
 * inline: il codice originale è compilato con l'ABI di MSVC e non può usare la
 * libstdc++ di VitaSDK. */
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef long streampos;
typedef long streamoff;

class ios {
public:
	enum open_mode { in = 1, out = 2, ate = 4, app = 8, trunc = 0x10, nocreate = 0x20, noreplace = 0x40, binary = 0x80 };
	enum seek_dir { beg = 0, cur = 1, end = 2 };
	enum { skipws = 1, showpoint = 0x100, fixed = 0x1000 };
	enum { goodbit = 0, eofbit = 1, failbit = 2, badbit = 4 };
};

class streambuf {
public:
	virtual ~streambuf() {}
	virtual int  read(char *p, int n) = 0;
	virtual int  write(const char *p, int n) = 0;
	virtual long seek(long off, int dir, int mode) = 0;
};

class strstreambuf : public streambuf {
public:
	strstreambuf(int n = 0) : m_p(0), m_size(0), m_get(0), m_put(0), m_end(0), m_dynamic(true) { if (n > 0) grow(n); }
	strstreambuf(char *p, int n, int filled) : m_p(p), m_size(n), m_get(0), m_put(0), m_end(filled), m_dynamic(false) {}
	virtual ~strstreambuf() { if (m_dynamic) free(m_p); }
	virtual int read(char *p, int n) {
		int avail = (m_end > m_put ? m_end : m_put) - m_get;
		if (n > avail) n = avail;
		if (n > 0) { memcpy(p, m_p + m_get, n); m_get += n; }
		return n > 0 ? n : 0;
	}
	virtual int write(const char *p, int n) {
		if (m_put + n > m_size) { if (m_dynamic) grow(m_put + n); else n = m_size - m_put; }
		if (n > 0) { memcpy(m_p + m_put, p, n); m_put += n; }
		return n > 0 ? n : 0;
	}
	virtual long seek(long off, int dir, int mode) {
		long e = m_end > m_put ? m_end : m_put;
		int &pos = (mode & ios::out) ? m_put : m_get;
		long np = dir == ios::beg ? off : dir == ios::cur ? pos + off : e + off;
		if (np < 0 || np > e) return -1;
		if (m_end < e) m_end = e;
		return pos = (int)np;
	}
	char *str() { return m_p; }
	int pcount() const { return m_put; }
private:
	void grow(int n) { int s = m_size ? m_size : 512; while (s < n) s *= 2; m_p = (char *)realloc(m_p, s); m_size = s; }
	char *m_p; int m_size, m_get, m_put, m_end; bool m_dynamic;
};

class filebuf : public streambuf {
public:
	filebuf() : m_f(0) {}
	virtual ~filebuf() { close(); }
	bool open(const char *name, int mode) {
		close();
		const char *m;
		if (mode & ios::app) m = "ab+";
		else if ((mode & ios::out) && (!(mode & ios::in) || (mode & ios::trunc))) m = "wb+";
		else if (mode & ios::out) m = "rb+";
		else m = "rb";
		m_f = fopen(name, m);
		return m_f != 0;
	}
	void close() { if (m_f) fclose(m_f); m_f = 0; }
	bool is_open() const { return m_f != 0; }
	virtual int read(char *p, int n) { return m_f ? (int)fread(p, 1, n, m_f) : 0; }
	virtual int write(const char *p, int n) { return m_f ? (int)fwrite(p, 1, n, m_f) : 0; }
	virtual long seek(long off, int dir, int) {
		if (!m_f || fseek(m_f, off, dir == ios::beg ? SEEK_SET : dir == ios::cur ? SEEK_CUR : SEEK_END)) return -1;
		return ftell(m_f);
	}
private:
	FILE *m_f;
};

class stream_state : public ios {
public:
	stream_state() : m_buf(0), m_state(0), m_flags(skipws), m_gcount(0) {}
	virtual ~stream_state() {}
	int  eof() const  { return m_state & eofbit; }
	int  fail() const { return m_state & (failbit | badbit); }
	int  good() const { return m_state == 0; }
	int  operator!() const { return fail(); }
	operator void *() const { return fail() ? 0 : (void *)this; }
	void clear(int s = 0) { m_state = s; }
	long flags() const { return m_flags; }
	long flags(long f) { long o = m_flags; m_flags = f; return o; }
	streambuf *rdbuf() const { return m_buf; }
protected:
	streambuf *m_buf; int m_state; long m_flags; int m_gcount;
};

class istream : public virtual stream_state {
public:
	istream() {}
	int get() { char c; if (m_buf->read(&c, 1) == 1) { m_gcount = 1; return (unsigned char)c; } m_gcount = 0; m_state |= eofbit; return EOF; }
	istream &get(char &c) { int v = get(); if (v == EOF) m_state |= failbit; else c = (char)v; return *this; }
	istream &read(char *p, int n) { m_gcount = m_buf->read(p, n); if (m_gcount < n) m_state |= eofbit | failbit; return *this; }
	istream &read(unsigned char *p, int n) { return read((char *)p, n); }
	int gcount() const { return m_gcount; }
	istream &seekg(long p) { return seekg(p, beg); }
	istream &seekg(long o, seek_dir d) { if (m_buf->seek(o, d, in) < 0) m_state |= failbit; else m_state &= ~eofbit; return *this; }
	long tellg() { return m_buf->seek(0, cur, in); }
	istream &operator>>(char &v)           { int c; do c = get(); while (c == ' ' || (c >= 9 && c <= 13)); if (c == EOF) m_state |= failbit; else v = (char)c; return *this; }
	istream &operator>>(unsigned char &v)  { char c; if (*this >> c) v = (unsigned char)c; return *this; }
	istream &operator>>(int &v)            { char t[64]; if (token(t)) v = (int)strtol(t, 0, 10); return *this; }
	istream &operator>>(unsigned int &v)   { char t[64]; if (token(t)) v = (unsigned)strtoul(t, 0, 10); return *this; }
	istream &operator>>(long &v)           { char t[64]; if (token(t)) v = strtol(t, 0, 10); return *this; }
	istream &operator>>(unsigned long &v)  { char t[64]; if (token(t)) v = strtoul(t, 0, 10); return *this; }
	istream &operator>>(short &v)          { char t[64]; if (token(t)) v = (short)strtol(t, 0, 10); return *this; }
	istream &operator>>(float &v)          { char t[64]; if (token(t)) v = (float)strtod(t, 0); return *this; }
private:
	bool token(char *t) {
		int c, n = 0;
		do c = get(); while (c == ' ' || c == '\t' || c == '\r' || c == '\n');
		while (c != EOF && c != ' ' && c != '\t' && c != '\r' && c != '\n' && n < 63) { t[n++] = (char)c; c = get(); }
		t[n] = 0;
		if (!n) m_state |= failbit;
		return n > 0;
	}
};

class ostream : public virtual stream_state {
public:
	ostream() {}
	ostream &write(const char *p, int n) { if (m_buf->write(p, n) != n) m_state |= badbit; return *this; }
	ostream &write(const unsigned char *p, int n) { return write((const char *)p, n); }
	ostream &put(char c) { return write(&c, 1); }
	ostream &flush() { return *this; }
	ostream &seekp(long p) { m_buf->seek(p, beg, out); return *this; }
	long tellp() { return m_buf->seek(0, cur, out); }
	ostream &operator<<(const char *s) { return write(s, (int)strlen(s)); }
	ostream &operator<<(char c) { return put(c); }
	ostream &operator<<(unsigned char c) { return put((char)c); }
	ostream &operator<<(int v)           { char t[32]; return write(t, sprintf(t, "%d", v)); }
	ostream &operator<<(unsigned int v)  { char t[32]; return write(t, sprintf(t, "%u", v)); }
	ostream &operator<<(long v)          { char t[32]; return write(t, sprintf(t, "%ld", v)); }
	ostream &operator<<(unsigned long v) { char t[32]; return write(t, sprintf(t, "%lu", v)); }
	ostream &operator<<(double v)        { char t[352]; return write(t, sprintf(t, (m_flags & fixed) ? "%.6f" : (m_flags & showpoint) ? "%#g" : "%g", v)); }
	ostream &operator<<(float v)         { return *this << (double)v; }
	ostream &operator<<(ostream &(*f)(ostream &)) { return f(*this); }
};
inline ostream &endl(ostream &o) { return o.put('\n'); }
inline ostream &ends(ostream &o) { return o.put('\0'); }

class iostream : public istream, public ostream {
public:
	iostream() {}
	iostream(streambuf *b) { m_buf = b; }
};
