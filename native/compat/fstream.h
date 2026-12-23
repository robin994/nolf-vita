#pragma once
#include <iostream.h>
class ifstream : public istream {
public:
	ifstream() { m_buf = &m_file; }
	ifstream(const char *n, int mode = ios::in) { m_buf = &m_file; open(n, mode); }
	void open(const char *n, int mode = ios::in) { if (!m_file.open(n, (mode | in) & ~out)) m_state |= failbit; }
	void close() { m_file.close(); }
	int is_open() const { return m_file.is_open(); }
private: filebuf m_file;
};
class ofstream : public ostream {
public:
	ofstream() { m_buf = &m_file; }
	ofstream(const char *n, int mode = ios::out) { m_buf = &m_file; open(n, mode); }
	void open(const char *n, int mode = ios::out) { if (!m_file.open(n, mode | out)) m_state |= failbit; }
	void close() { m_file.close(); }
	int is_open() const { return m_file.is_open(); }
private: filebuf m_file;
};
class fstream : public iostream {
public:
	fstream() { m_buf = &m_file; }
	fstream(const char *n, int mode) { m_buf = &m_file; open(n, mode); }
	void open(const char *n, int mode) { if (!m_file.open(n, mode)) m_state |= failbit; }
	void close() { m_file.close(); }
	int is_open() const { return m_file.is_open(); }
private: filebuf m_file;
};
