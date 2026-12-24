// The setup's own installer for a release folder (native.cpp). It works on a thread and reports in the event lines
// of install.py.
#ifndef PORT_SETUP_NATIVE_H
#define PORT_SETUP_NATIVE_H
#include <string>

// root: the folder with the game and its .dat, ends in '/'. iso: the European disc image (PAL, SLES-54945).
void Native_Start(const std::string &root, const std::string &iso);
int Native_CheckImage(const std::string &path);                    // 1 the original European disc, 5 a changed one, 3 not a disc image, 4 another disc
bool Native_Poll(std::string &line);                               // the next event line, if there is one
bool Native_Running(void);
void Native_Cancel(void);
void Native_Join(void);                                            // at exit: cancel and wait
bool Native_Installed(const std::string &root);                    // the game data is unpacked already

#endif
