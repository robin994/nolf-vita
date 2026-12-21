#pragma once
namespace script {
enum class Entry { Fresh, Continue, Retry };
void reset(Entry entry=Entry::Fresh);
void run(const char*);
void update(float);
void receive(const char*,const char*);
void objective(const char*,int);
int first();
bool has(int);
bool done(int);
const char* label(int);
}
