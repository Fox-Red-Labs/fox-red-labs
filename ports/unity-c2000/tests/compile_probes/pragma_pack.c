#pragma pack(1)
struct b { unsigned char k; unsigned int l; unsigned long s; };
#pragma pack()
int z = sizeof(struct b);
