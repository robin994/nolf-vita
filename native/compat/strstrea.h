#pragma once
#include <iostream.h>
class istrstream : public istream {
public:
	istrstream(const char *p, int n) : m_str((char *)p, n, n) { m_buf = &m_str; }
	istrstream(const char *p) : m_str((char *)p, (int)strlen(p), (int)strlen(p)) { m_buf = &m_str; }
private: strstreambuf m_str;
};
class ostrstream : public ostream {
public:
	ostrstream(char *p, int n, int = ios::out) : m_str(p, n, 0) { m_buf = &m_str; }
	int pcount() const { return m_str.pcount(); }
	char *str() { return m_str.str(); }
private: strstreambuf m_str;
};
class strstream : public iostream {
public:
	strstream(char *p, int n, int = ios::in | ios::out) : m_str(p, n, 0) { m_buf = &m_str; }
	char *str() { return m_str.str(); }
private: strstreambuf m_str;
};
