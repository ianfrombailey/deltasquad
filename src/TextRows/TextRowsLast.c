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
int R_00279efc();
int DAT_00000005;
int DAT_00000006;
// 00291733

int Text_00291733(int param_1,int *param_2,undefined4 param_3,undefined4 param_4,int param_5,
                int param_6,int param_7)
{
  int iVar1;
  int iVar2;
  uint uVar3;
  int iVar4;
  int *piVar5;
  uint *puVar6;
  int *piVar7;
  int iVar8;
  int iVar9;
  int *piStack_4c;
  uint local_3c [4];
  int local_2c;
  int local_28;
  int local_24;
  int *local_20;
  int local_1c;
  int *local_18;
  int local_14;
  int local_10;
  int local_c;
  int local_8;
  local_14 = 0;
  iVar9 = *(int *)(param_1 + 0x7154);
  iVar1 = *(int *)(param_1 + 0x46c4);
  local_8 = param_5;
  local_1c = param_5;
  local_10 = param_5;
  local_28 = iVar9;
  local_18 = (int *)0x1;
  if (param_5 < param_6) {
    local_18 = (int *)0x3;
  }
  else if (param_6 < param_5) {
    local_18 = (int *)&DAT_00000005;
    local_14 = *(int *)(iVar1 + 100 + *param_2 * 4);
    iVar8 = 0xe;
    piVar7 = param_2;
    do {
      piVar7 = piVar7 + 1;
      iVar4 = *(int *)(iVar1 + 100 + (*piVar7 + iVar8) * 4);
      if (local_14 <= iVar4) {
        local_14 = iVar4;
      }
      iVar8 = iVar8 + 0xe;
    } while (iVar8 < 0x38);
  }
  local_c = 0;
  local_24 = (int)((ulonglong)*(ushort *)(param_1 + 0xe) /
                  (ulonglong)(longlong)(int)(uint)*(ushort *)(param_1 + 0x14));
  piVar7 = (int *)(iVar1 + 0x40);
  local_20 = (int *)0x4;
  do {
    local_c = local_c + *piVar7 * local_24;
    piVar7 = piVar7 + 1;
    local_20 = (int *)((int)local_20 + -1);
  } while (local_20 != (int *)0x0);
  if (local_c == 0) {
    local_c = local_24;
  }
  local_20 = (int *)0x0;
  piStack_4c = local_18;
  do {
    if (piStack_4c == (int *)0x0) {
switchD_002917f6_caseD_1:
      return local_8;
    }
LAB_002917ed:
                    
    switch((long)piStack_4c) {
    case 0x1:
    case 0x2:
      goto switchD_002917f6_caseD_1;
    case 0x3:
      puVar6 = local_3c;
      local_18 = (int *)(iVar1 + 0x40);
      iVar8 = 0;
      local_20 = (int *)0x0;
      local_24 = (int)param_2 - (int)puVar6;
      do {
        iVar4 = local_28;
        if (-1 < iVar8) {
          if (iVar8 < 0xf) {
            *puVar6 = 0;
          }
          else if (iVar8 < 0x2b) {
            iVar2 = *(int *)(local_24 + (int)puVar6) + 1;
            if ((iVar2 < 0xc) && (iVar2 = *(int *)(iVar1 + 100 + (iVar2 + iVar8) * 4), iVar2 != -1))
            {
              local_2c = *(int *)(iVar1 + 100 + (*(int *)(local_24 + (int)puVar6) + iVar8) * 4);
              uVar3 = (uint)(*(int *)(iVar9 + iVar2 * 8) - *(int *)(iVar9 + local_2c * 8)) /
                      (uint)*(ushort *)(param_1 + 0x14);
              local_20 = (int *)((int)local_20 + *local_18 * uVar3);
              *puVar6 = uVar3;
              iVar9 = iVar4;
            }
          }
        }
        local_18 = local_18 + 1;
        iVar8 = iVar8 + 0xe;
        puVar6 = puVar6 + 1;
      } while (iVar8 < 0x38);
      param_5 = param_5 + (int)local_20;
      if (param_5 == local_10) {
LAB_00291a1e:
        piStack_4c = (int *)0x2;
        local_8 = param_5;
      }
      else if (param_7 < param_5) {
        piStack_4c = (int *)0x1;
        local_8 = local_10;
      }
      else {
        piStack_4c = (int *)0x7;
      }
LAB_002918a5:
      local_10 = param_5;
      break;
    case 0x4:
      local_2c = param_5 - local_1c;
      iVar8 = R_00279efc();
      *(int *)(iVar1 + 0x54) = *(int *)(iVar1 + 0x54) + iVar8;
      param_5 = param_5 + *(int *)(iVar1 + 0x58) * iVar8;
      if ((param_6 < param_5) || (param_7 < param_5)) {
        piStack_4c = (int *)0x1;
        local_8 = param_5;
        if (param_7 <= param_5) {
          local_8 = param_7;
        }
      }
      else {
        piStack_4c = (int *)0x3;
      }
      local_10 = param_5;
      local_1c = param_5;
      break;
    case 0x5:
      iVar4 = 0;
      local_20 = (int *)(iVar1 + 0x40);
      iVar8 = (int)local_3c - (int)param_2;
      piVar7 = param_2;
      local_24 = iVar8;
      do {
        iVar2 = *piVar7;
        *(undefined4 *)(iVar8 + (int)piVar7) = 0;
        local_2c = *(int *)(iVar1 + 100 + (iVar2 + iVar4) * 4);
        if ((local_2c == local_14) &&
           (piVar5 = (int *)(*piVar7 + -1), local_18 = piVar5, -1 < (int)piVar5)) {
          *(uint *)(local_24 + (int)piVar7) =
               (uint)(*(int *)(iVar9 + local_2c * 8) -
                     *(int *)(iVar9 + *(int *)(iVar1 + 100 + (int)((int)piVar5 + iVar4) * 4) * 8)) /
               (uint)*(ushort *)(param_1 + 0x14);
          *piVar7 = (int)piVar5;
          param_5 = param_5 - *local_20 * *(int *)(local_24 + (int)piVar7);
          iVar8 = local_24;
          iVar9 = local_28;
        }
        local_20 = local_20 + 1;
        iVar4 = iVar4 + 0xe;
        piVar7 = piVar7 + 1;
      } while (iVar4 < 0x38);
      iVar8 = 0xe;
      piVar7 = param_2;
      do {
        piVar7 = piVar7 + 1;
        local_14 = *(int *)(iVar1 + 100 + (*piVar7 + iVar8) * 4);
        iVar8 = iVar8 + 0xe;
      } while (iVar8 < 0x38);
      if (param_6 <= param_5) {
        if (local_14 == *(int *)(iVar1 + 100)) {
          piStack_4c = (int *)0x0;
          goto LAB_00291a06;
        }
        if (param_5 != local_10) {
          piStack_4c = (int *)&DAT_00000006;
          goto LAB_002918a5;
        }
        goto LAB_00291a1e;
      }
      piStack_4c = (int *)0x1;
LAB_00291a06:
      local_8 = param_5;
      goto LAB_002918a5;
    case 0x6:
      local_2c = local_1c - param_5;
      iVar8 = R_00279efc();
      *(int *)(iVar1 + 0x54) = *(int *)(iVar1 + 0x54) - iVar8;
      param_5 = param_5 - *(int *)(iVar1 + 0x58) * iVar8;
      if (param_5 < param_6) {
        piStack_4c = (int *)0x1;
        local_8 = param_5;
      }
      else {
        piStack_4c = (int *)&DAT_00000005;
      }
      local_1c = param_5;
      local_10 = param_5;
      break;
    case 0x7:
      goto switchD_002917f6_caseD_7;
    default:
      piStack_4c = (int *)0x0;
    }
  } while( true );
switchD_002917f6_caseD_7:
  iVar8 = 0;
  local_18 = param_2;
  do {
    if ((((0x1b < iVar8) && (iVar8 < 0x2b)) && (iVar4 = *local_18 + 1, iVar4 < 0xc)) &&
       (*(int *)(iVar1 + 100 + (iVar8 + iVar4) * 4) != -1)) {
      *local_18 = iVar4;
    }
    local_18 = local_18 + 1;
    iVar8 = iVar8 + 0xe;
  } while (iVar8 < 0x38);
  if (param_6 < param_5) {
    piStack_4c = (int *)0x1;
    local_8 = param_5;
  }
  else {
    piStack_4c = (int *)0x4;
  }
  goto LAB_002917ed;
}


