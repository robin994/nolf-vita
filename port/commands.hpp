#pragma once
namespace script {
void reset();
void run(const char*);
void update(float);
void receive(const char*,const char*);
void objective(const char*,int);
bool has(int);
bool done(int);
const char* label(int);
}
