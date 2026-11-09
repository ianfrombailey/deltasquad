// rows that needed more text fixes to compile. some lines are replaced with an empty statement and marked.
// ghidra's text compiled as it stands, never read row by row and never linked or run.
// labelled "ghidra text" in progress/done.txt.
typedef unsigned char undefined1, undefined, byte, uchar, bool8, undefined3, uint3;
typedef unsigned short undefined2, ushort, word;
typedef unsigned int undefined4, uint, dword, ulong32;
typedef unsigned long long undefined5, undefined6, undefined7, undefined8, ulonglong, uint5, uint6, uint7, uint8;
typedef long long longlong;
typedef char sbyte, int3;
typedef long double float10, unkbyte10;
typedef int (code)();
typedef _Bool bool;
typedef unsigned int size_t;
typedef void *__compar_fn_t;
typedef struct { short sa_family; char sa_data[14]; } sockaddr;
typedef struct { char b[16]; } in_addr;
#define true 1
#define false 0
#define __thiscall
#define __fastcall
#define __cdecl
#define __stdcall
#define __regparm3
#define __pascal
int R_00015a5f();
int R_00033f2f();
int R_0005ddd3();
int R_0011e2c7();
int R_0015654b();
int R_0022ebb9();
int R_0022ebe2();
int R_0022efe9();
int R_0022f0de();
int R_0022f137();
int R_00279efc();
int R_0027ab5a();
int R_002941fc();
int R_0029424d();
int R_00299414();
int R_0029945d();
int R_0029d834();
int R_0029dad0();
int DAT_003ca610;
int DAT_003ca6c8;
int DAT_003cc854;
int DAT_003cc858;
int DAT_003d08a0;
int DAT_003d2354;
int DAT_003d8f04;
int DAT_0041c6d0;
int DAT_0041e550;
int DAT_0041e5e0;
int DAT_0041e670;
int DAT_0041e700;
int DAT_00429ae0;
int DAT_00429ae8;
int DAT_00429b24;
int DAT_00429b4c;
int DAT_00429b54;
int DAT_00429b60;
int DAT_00479d50;
code *DAT_00479e58;
int PTR_PTR_00430e68;
int _DAT_003c9e4c;
int _DAT_003d041c;
int _DAT_003d11b0;
int _DAT_003d69f8;
int _DAT_003d8960;
int _DAT_003d9be8;
int _DAT_003da1b0;
int _DAT_003db0c8;
int _DAT_003db430;
int _DAT_003dd6e0;
int _DAT_003fd174;
int _DAT_00404660;
int _DAT_004048e0;
int _DAT_00406638;
int _DAT_00406640;
int _DAT_00406648;
int _DAT_00406650;
int _DAT_00406658;
int _DAT_0041a284;
int _DAT_0041a288;
int _DAT_00429af4;
int _DAT_00429b08;
int _param_2;
int _param_6;
int extraout_ST1;
int in_EAX;
char *s_gt333_Postload_generating_LOD_mod_003ccb13;
int unaff_ESI;
// 00033e1f

void Text_00033e1f(int param_1)
{
  byte bVar1;
  int iVar2;
  undefined4 uVar3;
  undefined1 local_c [8];
  iVar2 = param_1;
  bVar1 = **(byte **)(param_1 + 0xc);
  *(byte **)(param_1 + 0xc) = *(byte **)(param_1 + 0xc) + 1;
  (*(code *)(&DAT_00479d50)[bVar1])(param_1,&param_1);
  *(int *)(iVar2 + 0xc) = *(int *)(iVar2 + 0xc) + 1;
  if (**(char **)(iVar2 + 0xc) == 'B') {
    *(char **)(iVar2 + 0xc) = *(char **)(iVar2 + 0xc) + 1;
    (*DAT_00479e58)(iVar2,0);
  }
  uVar3 = R_0011e2c7(local_c,param_1);
  R_00015a5f(uVar3);
  FString__D_FString();
  return;
}


// 0003ad99

void __fastcall Text_0003ad99(char *param_1,char *param_2,size_t param_3)
{
  _strncmp(param_1,param_2,param_3);
  return;
}


// 0003adbb

void __fastcall Text_0003adbb(void *param_1,size_t param_2,size_t param_3,__compar_fn_t param_4)
{
  _qsort(param_1,param_2,param_3,param_4);
  return;
}


// 00095312

int * __fastcall Text_00095312(int *param_1,int param_2)
{
  (**(code **)(*param_1 + 4))(param_2 + 4,4);
  (**(code **)(*param_1 + 4))(param_2 + 8,2);
  (**(code **)(*param_1 + 4))(param_2 + 10,2);
  (**(code **)(*param_1 + 4))(param_2 + 0xc,2);
  (**(code **)(*param_1 + 4))(param_2 + 0xe,2);
  (**(code **)(*param_1 + 4))(param_2 + 0x10,2);
  if (*(int *)(param_2 + 0x14) != 0) {
    (**(code **)(**(int **)(param_2 + 0x14) + 0x18))(param_1);
  }
  return param_1;
}


// 00098599

void __fastcall Text_00098599(int param_1)
{
  undefined4 uVar1;
  if (0 < *(int *)(param_1 + 8)) {
    uVar1 = (**(code **)(**(int **)(param_1 + 4) + 0x34))();
    (**(code **)(**(int **)(param_1 + 4) + 0x40))(*(undefined4 *)(param_1 + 8));
    operator_3c3c__TArray_FStaticMeshTriangle(*(undefined4 *)(param_1 + 4));
    *(int *)(param_1 + 8) = -*(int *)(param_1 + 8);
    (**(code **)(**(int **)(param_1 + 4) + 0x40))(uVar1);
  }
  return;
}


// 000ab329

void Text_000ab329(void)
{
  operator_3c3c__FModelUnknown64();
  return;
}


// 000ab32e

void Text_000ab32e(void)
{
  operator_3c3c__FBspSurf();
  return;
}


// 000ab9d1

void Text_000ab9d1(void)
{
  operator_3c3c__FBspNode();
  return;
}


// 00100057

void Text_00100057(void)
{
  int in_EAX;
  int unaff_ESI;
  if (**(char **)(in_EAX + 0xc) == 'B') {
    *(char **)(in_EAX + 0xc) = *(char **)(in_EAX + 0xc) + 1;
    (*DAT_00479e58)();
  }
  *(undefined2 *)(*(int *)(unaff_ESI + 0xc) + 0x24) = 0x1fd;
  return;
}


// 0022ead4

void __thiscall Text_0022ead4(int *param_1,int *param_2)
{
  int iVar1;
  int iVar2;
  int local_8;
  (**(code **)(*param_2 + 0x20))(*param_1,((param_1[1] << 3) >> 3) * 0x14);
  iVar1 = (param_1[1] << 3) >> 3;
  operator_3c3c__FCompactIndex(param_2);
  if ((char)param_2[4] != '\0') {
    if (*(char *)((int)param_2 + 0x17) != '\0') {
      R_0022efe9();
      iVar2 = 0;
      if (0 < iVar1) {
        do {
          R_0022ebb9();
          iVar2 = iVar2 + 1;
        } while (iVar2 < iVar1);
      }
      FString__D_FString();
      FString__D_FString();
      return;
    }
    if ((char)param_2[4] != '\0') {
      R_0022ebe2(iVar1,0);
    }
  }
  iVar2 = 0;
  if ((char)param_2[4] == '\0') {
    if (0 < iVar1) {
      do {
        R_0022ebb9();
        iVar2 = iVar2 + 1;
      } while (iVar2 < iVar1);
    }
  }
  else if (0 < iVar1) {
    local_8 = 0;
    do {
      if (*param_1 + local_8 != 0) {
        R_0022efe9();
      }
      R_0022ebb9();
      local_8 = local_8 + 0x14;
      iVar2 = iVar2 + 1;
    } while (iVar2 < iVar1);
  }
  return;
}


// 0022eed6

void __thiscall Text_0022eed6(int *param_1,int *param_2)
{
  int iVar1;
  int iVar2;
  int local_c;
  int local_8;
  (**(code **)(*param_2 + 0x20))(*param_1,((param_1[1] << 3) >> 3) << 4);
  iVar1 = (param_1[1] << 3) >> 3;
  operator_3c3c__FCompactIndex(param_2);
  if ((char)param_2[4] != '\0') {
    if (*(char *)((int)param_2 + 0x17) != '\0') {
      R_0022efe9();
      iVar2 = 0;
      if (0 < iVar1) {
        do {
          operator_3c3c__FString(param_2);
          operator_3c3c__FString(param_2);
          iVar2 = iVar2 + 1;
        } while (iVar2 < iVar1);
      }
      FString__D_FString();
      FString__D_FString();
      return;
    }
    if ((char)param_2[4] != '\0') {
      R_0015654b(iVar1,0);
    }
  }
  if ((char)param_2[4] == '\0') {
    local_8 = 0;
    if (0 < iVar1) {
      do {
        operator_3c3c__FString(param_2);
        operator_3c3c__FString(param_2);
        local_8 = local_8 + 1;
      } while (local_8 < iVar1);
    }
  }
  else {
    local_c = 0;
    if (0 < iVar1) {
      local_8 = 0;
      do {
        if (*param_1 + local_8 != 0) {
          R_0022efe9();
        }
        operator_3c3c__FString(param_2);
        operator_3c3c__FString(param_2);
        local_c = local_c + 1;
        local_8 = local_8 + 0x10;
      } while (local_c < iVar1);
    }
  }
  return;
}


// 0022eff9

void __thiscall Text_0022eff9(int *param_1,int *param_2)
{
  int iVar1;
  int iVar2;
  int local_8;
  (**(code **)(*param_2 + 0x20))(*param_1,((param_1[1] << 3) >> 3) * 0x24);
  iVar1 = (param_1[1] << 3) >> 3;
  operator_3c3c__FCompactIndex(param_2);
  if ((char)param_2[4] != '\0') {
    if (*(char *)((int)param_2 + 0x17) != '\0') {
      R_0022f137();
      iVar2 = 0;
      if (0 < iVar1) {
        do {
          R_0022f0de();
          iVar2 = iVar2 + 1;
        } while (iVar2 < iVar1);
      }
      R_00033f2f();
      FString__D_FString();
      return;
    }
    if ((char)param_2[4] != '\0') {
      R_0005ddd3(iVar1,0);
    }
  }
  iVar2 = 0;
  if ((char)param_2[4] == '\0') {
    if (0 < iVar1) {
      do {
        R_0022f0de();
        iVar2 = iVar2 + 1;
      } while (iVar2 < iVar1);
    }
  }
  else if (0 < iVar1) {
    local_8 = 0;
    do {
      if (*param_1 + local_8 != 0) {
        R_0022f137();
      }
      R_0022f0de();
      local_8 = local_8 + 0x24;
      iVar2 = iVar2 + 1;
    } while (iVar2 < iVar1);
  }
  return;
}


// 00246c08


void __fastcall Text_00246c08(int param_1)
{
  ushort *__buf;
  int iVar1;
  int iVar2;
  sockaddr local_18;
  int local_8;
  __buf = (ushort *)(param_1 + 0x2fc);
  iVar2 = 0;
  if (*__buf != 0) {
    local_18.sa_family = 2;
    (*(short *)((char *)&local_18.sa_data+0)) = XONLINES__ntohs(0x4e7);
    local_8 = 0;
    if (0 < *(int *)(param_1 + 0x348) << 3) {
      do {
        if (((local_8 <= *(int *)(param_1 + 0x2c8)) &&
            (iVar1 = *(int *)(param_1 + 0x344) + iVar2, *(int *)(iVar1 + 0xc) == 0)) &&
           ((*(uint *)(param_1 + 0x378) & *(uint *)(iVar1 + 0x18)) != 0)) {
          if (*(float *)(param_1 + 0x37c) < _DAT_003fd174) {
            (*(int *)((char *)&local_18.sa_data+2)) = *(undefined4 *)(iVar1 + 8);
            XONLINES__sendto(*(int *)(param_1 + 0x340),__buf,(uint)*__buf * 10 + 2,0,&local_18,0x10)
            ;
          }
          else {
            FOutputDevice__Logf(PTR_PTR_00430e68,"Dropped outgoing voice due to traffic");
          }
        }
        local_8 = local_8 + 1;
        iVar2 = iVar2 + 0x1c;
      } while (local_8 < (*(int *)(param_1 + 0x348) << 3) >> 3);
    }
    *__buf = 0;
  }
  *(undefined4 *)(param_1 + 0x330) = 0;
  return;
}


// 00290621


void Text_00290621(int *param_1,int *param_2)
{
  float *pfVar1;
  float fVar2;
  float fVar3;
  int iVar4;
  bool bVar5;
  ushort uVar6;
  float fVar7;
  int iVar8;
  int iVar9;
  int iVar10;
  ushort uVar11;
  ushort uVar12;
  byte bVar13;
  float10 fVar14;
  float10 extraout_ST1;
  int iStack_2c;
  int local_c;
  iVar10 = param_1[9];
  fVar2 = (float)param_1[0x12];
  iVar9 = param_1[10];
  local_c = param_1[0xb];
  fVar3 = (float)param_1[0xc];
  fVar7 = (float)param_1[0x11] - fVar2;
  if (fVar7 < _DAT_003d69f8) {
    fVar2 = (float)param_1[0x11] - _DAT_003d69f8;
    fVar7 = _DAT_003d69f8;
  }
  iVar4 = *param_1;
  iVar8 = 3;
  pfVar1 = (float *)(param_2 + 0x13);
  bVar5 = *pfVar1 < DAT_003ca610;
  if (iVar4 == 8000) {
    if (bVar5) goto LAB_00290783;
    if (*pfVar1 < fVar7 * DAT_003cc854 + fVar2) goto LAB_002909eb;
    if (*pfVar1 < fVar7 * DAT_00429ae8 + fVar2) {
LAB_002906d8:
      if ((ABS(fVar3 - *pfVar1) <= (float)_DAT_00406658) && ((float)param_2[0x16] <= _DAT_00406650))
      {
        if (((float)param_2[0x15] < DAT_00429ae8) &&
           ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) < (float)param_2[3]))
        goto LAB_00290842;
        if ((DAT_003d08a0 < (float)param_2[0x15]) && ((float)param_2[3] < DAT_003d08a0))
        goto LAB_00290d32;
        uVar11 = (ushort)((float)param_2[0x15] < (float)_DAT_00429b08) << 8 |
                 (ushort)((float)param_2[0x15] == (float)_DAT_00429b08) << 0xe;
LAB_00290755:
        if (uVar11 == 0) goto LAB_00290d32;
        uVar11 = (ushort)((float)param_2[0x15] < (float)_DAT_003dd6e0) << 8 |
                 (ushort)((float)param_2[0x15] == (float)_DAT_003dd6e0) << 0xe;
        goto LAB_00290769;
      }
    }
    else {
LAB_0029078a:
      if (DAT_003cc854 <= (float)param_2[0x15]) {
LAB_00290849:
        if (DAT_00429ae8 <= (float)param_2[0x15]) {
          if ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) <= (float)param_2[0x15]) {
LAB_00290d0a:
            if (_DAT_00406650 < (float)param_2[0x16]) goto LAB_00290d34;
            if (_DAT_003d041c < (float)param_2[3]) goto LAB_00290842;
          }
          else if (((fVar7 * DAT_003ca6c8 + fVar2 <= *pfVar1) ||
                   (_DAT_003da1b0 <= (float)param_2[0x16])) ||
                  ((float)_DAT_00406648 <= ABS(*pfVar1 - fVar3))) {
            if ((float)param_2[3] <= (float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)))
            goto LAB_002908bc;
LAB_00290842:
            iVar8 = 2;
            goto LAB_00290d34;
          }
        }
        else {
LAB_00290bc1:
          if (((fVar7 * DAT_003ca6c8 + fVar2 <= *pfVar1) || (DAT_003cc854 <= (float)param_2[0x16]))
             || ((float)_DAT_00406648 <= ABS(*pfVar1 - fVar3))) {
            if ((float)param_2[0x16] <= _DAT_00406650) {
              if (_DAT_003d8960 < (float)param_2[3]) goto LAB_00290842;
              if (((float)param_2[0x16] <= DAT_003d2354) &&
                 ((((((float)param_2[3] < DAT_003d08a0 && ((float)param_2[0x16] < _DAT_00404660)) &&
                    (*pfVar1 < fVar7 * _DAT_003d8960 + fVar2)) ||
                   ((DAT_003d08a0 < (float)param_2[0x15] && ((float)param_2[3] < DAT_00429ae8)))) ||
                  ((DAT_003ca6c8 < (float)param_2[0x15] &&
                   (((float)param_2[3] < DAT_003ca6c8 && ((float)param_2[0x16] < _DAT_00404660))))))
                 )) goto LAB_00290d32;
            }
            goto LAB_00290d34;
          }
        }
LAB_00290d32:
        iVar8 = 1;
      }
      else {
LAB_00290798:
        if ((*pfVar1 < fVar7 * DAT_003ca6c8 + fVar2) &&
           (((float)param_2[0x16] < _DAT_003da1b0 && (ABS(*pfVar1 - fVar3) < (float)_DAT_00406648)))
           ) {
          bVar13 = (float)param_2[3] < _DAT_003d8960 |
                   (byte)((ushort)((ushort)(NAN((float)param_2[3]) || NAN(_DAT_003d8960)) << 10) >>
                         8);
          goto LAB_00290bb1;
        }
LAB_002907d3:
        if (((float)param_2[3] < DAT_003d08a0) &&
           (((float)param_2[0x16] < _DAT_003d9be8 && (*pfVar1 < fVar7 * DAT_003d08a0 + fVar2))))
        goto LAB_00290d32;
        if ((_DAT_003d8960 < (float)param_2[3]) ||
           (((float)param_2[0x16] < DAT_003d2354 && (DAT_003d08a0 < (float)param_2[3]))))
        goto LAB_00290842;
      }
    }
  }
  else {
    if (iVar4 == 0x2b11) {
      if (!bVar5) {
        if (fVar7 * DAT_003cc854 + fVar2 <= *pfVar1) {
          if (fVar7 * DAT_00429ae8 + fVar2 <= *pfVar1) {
            if ((float)param_2[0x15] < DAT_003cc854) goto LAB_00290798;
            if ((float)param_2[0x15] < DAT_00429ae8) goto LAB_00290bc1;
            if ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) <= (float)param_2[0x15])
            goto LAB_00290d0a;
            if (((*pfVar1 < fVar7 * DAT_003ca6c8 + fVar2) && ((float)param_2[0x16] < _DAT_003da1b0))
               && (ABS(*pfVar1 - fVar3) < (float)_DAT_00406648)) goto LAB_00290d32;
            if ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) < (float)param_2[3])
            goto LAB_00290842;
LAB_002908bc:
            if (DAT_003ca6c8 <= (float)param_2[3]) {
              uVar11 = (ushort)((float)param_2[0x16] < _DAT_004048e0);
              uVar6 = (ushort)((float)param_2[0x16] == _DAT_004048e0);
              uVar12 = uVar11 << 8 | uVar6 << 0xe;
              if (_DAT_003d8960 < (float)param_2[3]) {
                if (uVar11 != 0 || uVar6 != 0) {
                  if (*pfVar1 <=
                      fVar7 * (float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) + fVar2)
                  goto LAB_00290d32;
                  goto LAB_00290842;
                }
                goto LAB_00290d34;
              }
            }
            else {
              uVar12 = (ushort)((float)param_2[0x16] < _DAT_004048e0) << 8 |
                       (ushort)((float)param_2[0x16] == _DAT_004048e0) << 0xe;
            }
            if (uVar12 != 0) goto LAB_00290d32;
            goto LAB_00290d34;
          }
LAB_00290a10:
          if ((ABS(fVar3 - *pfVar1) <= (float)_DAT_00406658) &&
             ((float)param_2[0x16] <= _DAT_00406650)) {
            if (((float)param_2[0x15] < DAT_00429ae8) &&
               ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) < (float)param_2[3]))
            goto LAB_00290842;
            if ((DAT_003d08a0 < (float)param_2[0x15]) && ((float)param_2[3] < DAT_003d08a0))
            goto LAB_00290d32;
            uVar11 = (ushort)((float)param_2[0x15] < DAT_00429ae8) << 8 |
                     (ushort)((float)param_2[0x15] == DAT_00429ae8) << 0xe;
            goto LAB_00290755;
          }
          goto LAB_00290d34;
        }
LAB_002909eb:
        uVar11 = (ushort)((float)param_2[0x16] < _DAT_003d11b0) << 8 |
                 (ushort)((float)param_2[0x16] == _DAT_003d11b0) << 0xe;
LAB_00290b0f:
        if ((uVar11 == 0) || ((float)_DAT_00406658 < ABS(fVar3 - *pfVar1))) goto LAB_00290d34;
        uVar11 = (ushort)((float)param_2[0x15] < (float)_DAT_003db0c8) << 8 |
                 (ushort)((float)param_2[0x15] == (float)_DAT_003db0c8) << 0xe;
LAB_00290769:
        if ((uVar11 == 0) && ((float)param_1[0xd] + (float)param_1[0xd] < (float)param_2[0x15]))
        goto LAB_00290d32;
      }
    }
    else if (iVar4 == 16000) {
      if (!bVar5) {
        if (fVar7 * DAT_003cc854 + fVar2 <= *pfVar1) {
          if (fVar7 * DAT_00429ae8 + fVar2 <= *pfVar1) goto LAB_0029078a;
          goto LAB_00290a10;
        }
        goto LAB_002909eb;
      }
    }
    else if (!bVar5) {
      if (fVar7 * DAT_003cc854 + fVar2 <= *pfVar1) {
        if (*pfVar1 < fVar7 * DAT_00429ae8 + fVar2) goto LAB_002906d8;
        if (DAT_003cc854 <= (float)param_2[0x15]) goto LAB_00290849;
        if (((fVar7 * DAT_003ca6c8 + fVar2 <= *pfVar1) || (_DAT_003da1b0 <= (float)param_2[0x16]))
           || ((float)_DAT_00406648 <= ABS(*pfVar1 - fVar3))) goto LAB_002907d3;
        bVar13 = (float)param_2[3] < (float)_DAT_00406638 |
                 (byte)((ushort)((ushort)(NAN((float)param_2[3]) || NAN((float)_DAT_00406638)) << 10
                                ) >> 8);
LAB_00290bb1:
        if ((POPCOUNT(bVar13) & 1U) != 0) goto LAB_00290d32;
        goto LAB_00290842;
      }
      uVar11 = (ushort)((float)param_2[0x16] < (float)_DAT_00406640) << 8 |
               (ushort)((float)param_2[0x16] == (float)_DAT_00406640) << 0xe;
      goto LAB_00290b0f;
    }
LAB_00290783:
    iVar8 = 0;
  }
LAB_00290d34:
  fVar3 = *pfVar1;
  iStack_2c = iVar8;
  if (iVar8 == 0) {
    if (local_c < 3) {
      iVar9 = 0;
    }
    iVar9 = iVar9 + -1;
    if (iVar9 < 1) {
      iVar9 = 0;
    }
    else {
      if ((fVar7 * DAT_003cc854 + fVar2 <= *pfVar1) &&
         (((float)param_2[0x15] <= DAT_003d08a0 || (DAT_003d08a0 <= (float)param_2[3])))) {
        if (((float)param_2[0x15] < DAT_00429ae8) &&
           ((float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) < (float)param_2[3])) {
          iStack_2c = 2;
          goto LAB_00290dc2;
        }
        if (((float)_DAT_00406658 < ABS(fVar3 - *pfVar1)) || (DAT_00429b54 < (float)param_2[0x16]))
        {
          iStack_2c = 3;
          goto LAB_00290dc2;
        }
      }
      iStack_2c = 1;
    }
  }
  else {
    iVar9 = 6;
  }
LAB_00290dc2:
  *param_2 = iStack_2c;
  if (iVar8 == 0) {
    local_c = 0;
  }
  else {
    local_c = local_c + 1;
  }
  if (500 < local_c) {
    local_c = 500;
  }
  if (500 < iVar10) {
    iVar10 = 500;
  }
  if (iStack_2c == 2) {
    iVar10 = iVar10 + 1;
    if (3 < iVar10) {
      R_0027ab5a();
      fVar14 = (float10)R_0027ab5a();
      fVar14 = (float10)log2(fVar14 * (float10)DAT_00429b60 + extraout_ST1);
      param_1[0x11] = (int)(float)((float10)0.3010299956639812 * fVar14 * (float10)_DAT_003c9e4c);
    }
    if ((float)param_1[0x11] < *pfVar1) {
      param_1[0x11] = (int)*pfVar1;
    }
  }
  else {
    iVar10 = 0;
  }
  param_1[9] = iVar10;
  param_1[0xb] = local_c;
  param_1[10] = iVar9;
  param_1[0xc] = (int)fVar3;
  return;
}


// 0029ba10


float10 Text_0029ba10(float param_1,float param_2,float param_3,float param_4,float param_5)
{
  float10 fVar1;
  float10 fVar2;
  if (param_1 < DAT_00429b24 != (param_1 == DAT_00429b24)) {
    param_2 = _DAT_00429af4;
  }
  fVar1 = (float10)param_2;
  if (_DAT_0041a288 <= param_1) {
    fVar2 = (float10)param_1 - (float10)_DAT_0041a288;
    if ((float10)param_4 * (float10)DAT_00429ae8 * fVar2 < (float10)DAT_00429ae0) {
      fVar2 = fVar2 + (float10)_DAT_0041a284;
    }
    param_1 = (float)fVar2;
    if (fVar1 < fVar2) {
      fVar1 = (float10)param_1;
    }
  }
  if ((fVar1 < (float10)param_3) && (_DAT_0041a284 <= param_3)) {
    if ((param_4 < param_5 * DAT_003d8f04) && (param_5 * DAT_003cc858 < param_4)) {
      fVar1 = (float10)param_3 * (float10)DAT_003ca6c8 +
              fVar1 * (float10)(float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1));
    }
    if (fVar1 < (float10)_DAT_0041a284) {
      fVar1 = fVar1 + (float10)_DAT_0041a284;
    }
  }
  return fVar1;
}


// 0029ddb7

void Text_0029ddb7(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4,int param_5,
                 undefined4 param_6,ushort *param_7,undefined4 param_8,undefined4 param_9,
                 int param_10,ushort *param_11)
{
  ushort *puVar1;
  short sVar2;
  undefined4 uVar3;
  int iVar4;
  undefined4 local_14;
  undefined4 local_10;
  undefined4 local_c;
  undefined4 local_8;
  puVar1 = param_11;
  if (param_10 == 0) {
    iVar4 = (int)(short)*param_7;
    if (iVar4 < (int)(uint)*param_11) {
      sVar2 = R_00279efc(param_1 + iVar4 * 4,(uint)*param_11 - (uint)*param_7);
      R_00299414(param_5 + (iVar4 - sVar2) * 4);
    }
    *param_7 = 0;
  }
  else {
    if ((int)(short)*param_7 < (int)(uint)*param_11) {
      do {
        uVar3 = R_00279efc(param_8,param_3,param_5,param_9,&local_14,*param_7,param_6,puVar1);
        R_0029d834(&local_10,&local_c,&local_8,&param_10,uVar3);
        R_0029dad0(param_1,param_5,param_4,param_2,param_7,local_14,local_10,local_c,local_8,
                     param_10,(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)));
      } while ((int)(short)*param_7 < (int)(uint)*puVar1);
    }
    *param_7 = *param_7 - *puVar1;
  }
  return;
}


// 0029f2ed


void Text_0029f2ed(ushort *param_1,int param_2,short param_3)
{
  ushort *puVar1;
  float *pfVar2;
  float fVar3;
  uint uVar4;
  bool bVar5;
  int *piVar6;
  int iVar7;
  uint *puVar8;
  ushort *puVar9;
  ushort *puVar10;
  int iVar11;
  uint uVar12;
  int iVar13;
  undefined4 local_2c;
  undefined2 local_28;
  uint local_24;
  int local_1c;
  int *local_18;
  int local_14;
  undefined *local_10;
  uint *local_c;
  uint local_8;
  piVar6 = (int *)param_1;
  iVar11 = (int)param_3;
  local_c = *(uint **)((int)param_1 + 0x7154);
  local_18 = (int *)((int)param_1 + iVar11 * 5 * 4);
  local_18[0x11b4] = 0;
  local_18[0x11b5] = 0;
  local_18[0x11b6] = 0;
  if (*(int *)param_1 != 8000) {
    return;
  }
  if ((*(int *)((int)param_1 + 4) != 500) && (*(int *)((int)param_1 + 4) != 0x271)) {
    return;
  }
  local_14 = iVar11 * 4;
  iVar13 = *(int *)(local_14 + *(int *)((int)param_1 + 0x5970));
  if (iVar13 < 0) {
    return;
  }
  if (iVar13 < 2) {
    return;
  }
  if (3 < iVar13) {
    return;
  }
  local_2c = *(int *)((int)param_1 + 0x5930) +
             (*(int *)(*(int *)((int)param_1 + 0x4610) + 4 + param_2 * 0x1c) /
              (int)(uint)*(ushort *)((int)param_1 + 0xe) + iVar11) *
             (uint)*(ushort *)((int)param_1 + 0x14) * 0x138;
  if (*(float *)(local_2c + 0x4c) <= *(float *)(local_2c + 0x184)) {
    fVar3 = *(float *)(local_2c + 0x184);
  }
  else {
    fVar3 = *(float *)(local_2c + 0x4c);
  }
  fVar3 = (fVar3 - *(float *)((int)param_1 + 0x5920)) /
          (*(float *)((int)param_1 + 0x591c) - *(float *)((int)param_1 + 0x5920));
  if (*(int *)((int)param_1 + 4) == 0x271) {
    local_10 = &DAT_0041e550;
    if (iVar13 != 2) {
      local_10 = &DAT_0041e5e0;
    }
    local_24 = 0x41400000;
    local_1c = 1;
    iVar7 = _DAT_003c9e4c;
  }
  else {
    local_10 = &DAT_0041e670;
    if (iVar13 != 2) {
      local_10 = &DAT_0041e700;
    }
    local_1c = 0;
    local_24 = 0x41200000;
    iVar7 = DAT_00429b4c;
  }
  if (fVar3 < DAT_00429ae8) {
    puVar9 = (ushort *)((int)param_1 + (iVar11 * 5 + 0x11b2) * 4);
    if (iVar13 == 2) {
      *puVar9 = 1;
      *(undefined2 *)((int)local_18 + 0x46ca) = 3;
      param_1 = (ushort *)0x3;
    }
    else {
      *puVar9 = 2;
      *(undefined2 *)((int)local_18 + 0x46ca) = 3;
      *(undefined2 *)(local_18 + 0x11b3) = 5;
      param_1 = (ushort *)0x5;
    }
    puVar10 = (ushort *)((int)local_18 + 0x46ca);
    piVar6[0x11cb] = 0x40c00000;
    goto LAB_0029f78e;
  }
  if (fVar3 < (float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1))) {
    param_1 = (ushort *)0x0;
    local_8 = 0;
    puVar8 = local_c;
    do {
      if (*(short *)(((int)local_10 - (int)local_c) + (int)puVar8) != 0) {
        if (*(uint *)(local_14 + piVar6[0x11c3]) < *puVar8) break;
        param_1 = (ushort *)local_8;
      }
      local_8 = local_8 + 1;
      puVar8 = puVar8 + 2;
    } while ((int)local_8 < 0x12);
    if ((int)param_1 < 3) {
      param_1 = (ushort *)0x3;
    }
    puVar1 = (ushort *)(local_10 + (int)param_1 * 8);
    puVar9 = (ushort *)(piVar6 + iVar11 * 5 + 0x11b2);
    *puVar9 = *puVar1;
    puVar10 = (ushort *)((int)local_18 + 0x46ca);
    *puVar10 = puVar1[1];
    *(ushort *)(local_18 + 0x11b3) = puVar1[2];
    *(ushort *)((int)local_18 + 0x46ce) = puVar1[3];
    piVar6[0x11cb] = iVar7;
    goto LAB_0029f78e;
  }
  local_8 = *(uint *)(*(int *)((int)param_1 + 0x470c) + local_14);
  uVar4 = *(uint *)(local_14 + *(int *)((int)param_1 + 0x4708));
  uVar12 = uVar4;
  if ((uVar4 < local_c[0x1a]) &&
     ((local_c[0x14] <= uVar4 || (uVar12 = local_8, local_c[0xe] <= uVar4)))) {
    uVar12 = R_00279efc();
  }
  local_8 = uVar12;
  bVar5 = false;
  if ((*(int *)((int)param_1 + 0x5974) == 2) || (*(int *)((int)param_1 + 0x5974) == 3)) {
    pfVar2 = (float *)(*(int *)((int)param_1 + 0x5960) + local_14);
    if (*(float *)((int)param_1 + 0x595c) <= *pfVar2) {
      fVar3 = *pfVar2;
    }
    else {
      fVar3 = *(float *)((int)param_1 + 0x595c);
    }
    if (ABS(*(float *)((int)param_1 + 0x595c) - *pfVar2) / fVar3 <= (float)_DAT_003db430) {
      if (*(float *)((int)param_1 + 0x595c) <= *(float *)(local_2c + 4)) {
        fVar3 = *(float *)(local_2c + 4);
      }
      else {
        fVar3 = *(float *)((int)param_1 + 0x595c);
      }
      if (ABS(*(float *)((int)param_1 + 0x595c) - *(float *)(local_2c + 4)) / fVar3 <=
          (float)_DAT_003db430) {
        if (*(float *)(local_2c + 4) <= *(float *)(local_2c + 0x13c)) {
          fVar3 = *(float *)(local_2c + 0x13c);
        }
        else {
          fVar3 = *(float *)(local_2c + 4);
        }
        if (ABS(*(float *)(local_2c + 4) - *(float *)(local_2c + 0x13c)) / fVar3 <=
            (float)_DAT_003db430) goto LAB_0029f692;
      }
    }
    bVar5 = true;
    if (local_1c == 0) {
      local_8 = uVar4;
    }
  }
LAB_0029f692:
  iVar13 = 0;
  param_1 = (ushort *)0x0;
  puVar8 = local_c;
  do {
    iVar7 = (int)param_1;
    if ((*(short *)((int)puVar8 + ((int)local_10 - (int)local_c)) != 0) &&
       (iVar7 = iVar13, (int)local_8 < (int)*puVar8)) break;
    param_1 = (ushort *)iVar7;
    iVar13 = iVar13 + 1;
    puVar8 = puVar8 + 2;
  } while (iVar13 < 0x12);
  if ((int)param_1 < 3) {
    param_1 = (ushort *)0x3;
  }
  if ((bVar5) && (local_1c != 0)) {
    if (((int)param_1 < 10) && (local_c[0x14] < *(uint *)(local_14 + piVar6[0x11c4]))) {
      param_1 = (ushort *)0xa;
    }
    else if (((int)param_1 < 8) && (local_c[0x10] < *(uint *)(local_14 + piVar6[0x11c4]))) {
      param_1 = (ushort *)0x8;
    }
    else if (((int)param_1 < 7) && (local_c[0xe] < *(uint *)(local_14 + piVar6[0x11c4]))) {
      param_1 = (ushort *)0x7;
    }
    else if (((int)param_1 < 5) && (local_c[10] < *(uint *)(local_14 + piVar6[0x11c4]))) {
      param_1 = (ushort *)0x5;
    }
  }
  puVar1 = (ushort *)(local_10 + (int)param_1 * 8);
  puVar9 = (ushort *)(piVar6 + iVar11 * 5 + 0x11b2);
  *puVar9 = *puVar1;
  puVar10 = (ushort *)((int)local_18 + 0x46ca);
  *puVar10 = puVar1[1];
  *(ushort *)(local_18 + 0x11b3) = puVar1[2];
  *(ushort *)((int)local_18 + 0x46ce) = puVar1[3];
  piVar6[0x11cb] = local_24;
LAB_0029f78e:
  if (piVar6[0x11cc] == 1) {
    local_8 = 0;
    local_2c = 0x270f270f;
    local_28 = 9999;
    if (*puVar9 != 0) {
      uVar4 = *(uint *)(local_14 + piVar6[0x11c4]);
      local_24 = (uint)*puVar9;
      param_1 = puVar10;
      do {
        if (local_c[(uint)*param_1 * 2] <= uVar4) {
          uVar12 = local_8 & 0xffff;
          local_8 = local_8 + 1;
          *(ushort *)((int)&local_2c + uVar12 * 2) = *param_1;
        }
        param_1 = param_1 + 1;
        local_24 = local_24 - 1;
      } while (local_24 != 0);
      if ((ushort)local_8 != 0) {
        *puVar9 = (ushort)local_8;
        *puVar10 = (ushort)local_2c;
        *(undefined2 *)(local_18 + 0x11b3) = (*(short *)((char *)&local_2c+2));
        *(undefined2 *)((int)local_18 + 0x46ce) = local_28;
        return;
      }
    }
    param_1 = (ushort *)0x0;
    local_8 = 0;
    iVar11 = (int)local_10 - (int)local_c;
    do {
      if (*(short *)((int)local_c + iVar11) != 0) {
        if (*(uint *)(local_14 + piVar6[0x11c4]) < *local_c) break;
        param_1 = (ushort *)local_8;
      }
      local_8 = local_8 + 1;
      local_c = local_c + 2;
    } while ((int)local_8 < 0x12);
  }
  else {
    if (local_c[(int)param_1 * 2] <= *(uint *)(local_14 + piVar6[0x11c4])) {
      return;
    }
    param_1 = (ushort *)0x0;
    local_8 = 0;
    iVar11 = (int)local_10 - (int)local_c;
    do {
      if (*(short *)((int)local_c + iVar11) != 0) {
        if (*(uint *)(local_14 + piVar6[0x11c4]) < *local_c) break;
        param_1 = (ushort *)local_8;
      }
      local_8 = local_8 + 1;
      local_c = local_c + 2;
    } while ((int)local_8 < 0x12);
  }
  *puVar9 = 1;
  *puVar10 = (ushort)param_1;
  return;
}


// 002a0d93

void Text_002a0d93(int param_1,short param_2,int param_3,short *param_4,float *param_5,short param_6,
                 short param_7,uint param_8)
{
  float fVar1;
  float fVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  float *pfVar7;
  short sVar8;
  uint uVar9;
  int iVar10;
  float afStackY_40518 [65532];
  float local_514 [320];
  int local_14;
  int local_10;
  uint local_c;
  uint local_8;
  local_c = param_8 >> 1 & 0x7fff;
  R_0029945d(local_514,param_8 * 2);
  iVar6 = (int)param_2;
  param_8 = param_8 & 0xffff;
  local_8 = param_8;
  if (iVar6 < (int)param_8) {
    iVar3 = (int)(short)local_c;
    iVar10 = iVar6;
    do {
      param_8 = local_8;
      iVar4 = iVar10 / iVar3;
      iVar5 = iVar4;
      if (iVar4 < 1) {
        iVar5 = 0;
      }
      if (iVar5 < 1) {
        if (iVar4 < 1) {
          iVar4 = 0;
        }
      }
      else {
        iVar4 = 1;
      }
      iVar5 = (uint)*(ushort *)(param_3 + (short)iVar4 * 2) + iVar10;
      if (iVar5 < (int)(local_8 + iVar6)) {
        fVar2 = (*(float *)(param_1 + iVar5 * 4) + *(float *)(iVar10 * 4 + param_1)) * DAT_00429ae8;
      }
      else {
        fVar2 = *(float *)(iVar10 * 4 + param_1);
      }
      param_2 = param_2 + 1;
      local_514[iVar10 - iVar6] = fVar2;
      iVar10 = (int)param_2;
    } while (iVar10 < (int)param_8);
  }
  fVar2 = 0.0;
  _param_2 = 0;
  iVar3 = (int)param_7 / 2;
  iVar10 = iVar6;
  if (iVar6 <= iVar3) {
    iVar10 = iVar3;
  }
  for (; (int)(short)iVar10 < (int)param_8; iVar10 = iVar10 + 1) {
    fVar1 = local_514[(short)iVar10 - iVar6];
    if (fVar2 < fVar1 != (fVar2 == fVar1)) {
      fVar2 = local_514[(short)iVar10 - iVar6];
      _param_2 = iVar10;
    }
  }
  *param_5 = fVar2;
  *param_4 = param_2;
  iVar10 = iVar6 + 2;
  if (iVar6 + 2 <= iVar3) {
    iVar10 = iVar3;
  }
  local_14 = param_8 - 2;
  iVar3 = (int)(short)iVar10;
  if (local_14 <= (short)iVar10) {
    iVar3 = local_14;
  }
  (*(short *)((char *)&param_8+0)) = (short)iVar3;
  do {
    iVar10 = (int)(short)param_8;
    if (local_14 <= iVar10) {
      return;
    }
    local_10 = iVar10 * 4;
    pfVar7 = local_514 + (iVar10 - iVar6);
    if ((((pfVar7[-1] < *pfVar7) && (local_514[(iVar10 + -2) - iVar6] < *pfVar7)) &&
        (pfVar7[1] < *pfVar7)) && (local_514[(iVar10 + 2) - iVar6] < *pfVar7)) {
      iVar4 = iVar10 / (int)(short)local_c;
      iVar5 = iVar4;
      if (iVar4 < 1) {
        iVar5 = 0;
      }
      if (iVar5 < 1) {
        if (iVar4 < 1) {
          iVar4 = 0;
        }
      }
      else {
        iVar4 = 1;
      }
      local_8 = (uint)*(ushort *)(param_3 + (short)iVar4 * 2);
      uVar9 = param_2 - iVar10 >> 0x1f;
      sVar8 = (short)((int)((param_2 - iVar10 ^ uVar9) - uVar9) % (int)local_8);
      if (((sVar8 < 5) || ((int)(local_8 - 5) < (int)sVar8)) &&
         (((float)local_8 * (float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1)) +
           (float)(int)param_6 < (float)iVar10 &&
          ((DAT_003ca6c8 * fVar2 < *pfVar7 &&
           (*pfVar7 * DAT_00429ae8 < *(float *)(iVar10 * 4 + param_1))))))) {
        *param_5 = local_514[(short)iVar3 - iVar6];
        *param_4 = (short)iVar3;
        return;
      }
    }
    iVar3 = iVar3 + 1;
    (*(short *)((char *)&param_8+0)) = (short)iVar3;
  } while( true );
}


// 002aa97f

void Text_002aa97f(float param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4,
                 float *param_5,short param_6)
{
  undefined4 uVar1;
  uint uVar2;
  uint uVar3;
  float10 fVar4;
  uVar1 = param_2;
  uVar2 = (int)(param_6 * 0x757 + ((uint)param_1 & 0xffff)) % 0xffff;
  _param_6 = (int)(short)param_2;
  uVar2 = (uVar2 * 0xc34b) / ((uVar2 % 9) * 5 + 6);
  uVar3 = (int)uVar2 >> 0x1f;
  R_00299414(&DAT_0041c6d0 +
               (short)((longlong)(ulonglong)((uVar2 ^ uVar3) - uVar3 & 0xffff) %
                      (longlong)(1000 - _param_6)) * 4,param_3,param_2);
  R_002941fc(param_4,&param_1,uVar1);
  fVar4 = (float10)R_0029424d(param_3,param_3,uVar1);
  *param_5 = (float)(((float10)param_1 *
                     (float10)(float)(*(int *)((char *)&s_gt333_Postload_generating_LOD_mod_003ccb13+1))) /
                    SQRT(fVar4 / (float10)_param_6));
  return;
}


