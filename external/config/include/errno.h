#pragma once
int *_errno(void);
#define errno (*_errno())
#define ENOMEM 12
#define EINVAL 22
#define ERANGE 34
