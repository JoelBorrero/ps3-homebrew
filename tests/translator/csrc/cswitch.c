/* cswitch: dense switches in compiled C (translator test, written for this project; see docs/translator.md). A small
 * bytecode interpreter whose switch has 20 dense cases with distinct bodies, in a noinline function, so GCC
 * compiles it to a jump table (an indirect BR); and a second dense switch returning strings. */
#include "tiny.h"

enum {
  OP_HALT, OP_PUSH, OP_DUP, OP_DROP, OP_SWAP, OP_ADD, OP_SUB, OP_MUL, OP_DIVU, OP_AND, OP_OR, OP_XOR, OP_SHL,
  OP_SHR, OP_NEG, OP_JNZ, OP_JMP, OP_PRINT, OP_OVER, OP_INC, OP_COUNT
};

/* Runs code (one byte per op; PUSH, JNZ and JMP take one more byte) and returns the number of ops executed. */
__attribute__((noinline)) static unsigned run(const unsigned char *code, uint64_t *stack)
{
  unsigned pc = 0, sp = 0, steps = 0;
  for (;;) {
    unsigned char op = code[pc++];
    uint64_t a, b;
    steps++;
    switch (op) {
    case OP_HALT:
      return steps;
    case OP_PUSH:
      stack[sp++] = code[pc++];
      break;
    case OP_DUP:
      stack[sp] = stack[sp - 1];
      sp++;
      break;
    case OP_DROP:
      sp--;
      break;
    case OP_SWAP:
      a = stack[sp - 1];
      stack[sp - 1] = stack[sp - 2];
      stack[sp - 2] = a;
      break;
    case OP_ADD:
      sp--;
      stack[sp - 1] += stack[sp];
      break;
    case OP_SUB:
      sp--;
      stack[sp - 1] -= stack[sp];
      break;
    case OP_MUL:
      sp--;
      stack[sp - 1] *= stack[sp];
      break;
    case OP_DIVU:
      sp--;
      b = stack[sp];
      stack[sp - 1] = b ? stack[sp - 1] / b : 0;
      break;
    case OP_AND:
      sp--;
      stack[sp - 1] &= stack[sp];
      break;
    case OP_OR:
      sp--;
      stack[sp - 1] |= stack[sp];
      break;
    case OP_XOR:
      sp--;
      stack[sp - 1] ^= stack[sp];
      break;
    case OP_SHL:
      sp--;
      stack[sp - 1] <<= stack[sp] & 63;
      break;
    case OP_SHR:
      sp--;
      stack[sp - 1] >>= stack[sp] & 63;
      break;
    case OP_NEG:
      stack[sp - 1] = 0 - stack[sp - 1];
      break;
    case OP_JNZ:
      a = stack[--sp];
      if (a)
        pc = code[pc];
      else
        pc++;
      break;
    case OP_JMP:
      pc = code[pc];
      break;
    case OP_PRINT:
      print_str("vm ");
      print_hex(stack[sp - 1]);
      print_nl();
      break;
    case OP_OVER:
      stack[sp] = stack[sp - 2];
      sp++;
      break;
    case OP_INC:
      stack[sp - 1]++;
      break;
    default:
      print_str("bad op\n");
      return steps;
    }
  }
}

/* A dense switch that returns a name for each op. */
__attribute__((noinline)) static const char *op_name(unsigned op)
{
  switch (op) {
  case OP_HALT: return "halt";
  case OP_PUSH: return "push";
  case OP_DUP: return "dup";
  case OP_DROP: return "drop";
  case OP_SWAP: return "swap";
  case OP_ADD: return "add";
  case OP_SUB: return "sub";
  case OP_MUL: return "mul";
  case OP_DIVU: return "divu";
  case OP_AND: return "and";
  case OP_OR: return "or";
  case OP_XOR: return "xor";
  case OP_SHL: return "shl";
  case OP_SHR: return "shr";
  case OP_NEG: return "neg";
  case OP_JNZ: return "jnz";
  case OP_JMP: return "jmp";
  case OP_PRINT: return "print";
  case OP_OVER: return "over";
  case OP_INC: return "inc";
  default: return "?";
  }
}

/* Factorials 1..12 by a loop: counter n on the stack under the running product. */
static const unsigned char prog_fact[] = {
  OP_PUSH, 1,                  /* product */
  OP_PUSH, 1,                  /* n */
  /* 4: loop */
  OP_DUP, OP_PUSH, 13, OP_SUB, OP_JNZ, 12, OP_JMP, 30,
  /* 12: body: product *= n; print; n++ */
  OP_SWAP, OP_OVER, OP_MUL, OP_PRINT, OP_SWAP, OP_INC, OP_JMP, 4,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  /* 30: */
  OP_DROP, OP_HALT
};

/* A mix of every other op on fixed values. */
static const unsigned char prog_mix[] = {
  OP_PUSH, 200, OP_PUSH, 7, OP_DIVU, OP_PRINT,        /* 28 */
  OP_PUSH, 0, OP_DIVU, OP_PRINT,                      /* 0 */
  OP_PUSH, 0xf0, OP_PUSH, 0x3c, OP_AND, OP_PRINT,
  OP_PUSH, 0x0f, OP_OR, OP_PRINT,
  OP_PUSH, 0xff, OP_XOR, OP_PRINT,
  OP_PUSH, 60, OP_SHL, OP_PRINT,
  OP_PUSH, 61, OP_SHR, OP_PRINT,
  OP_NEG, OP_PRINT,
  OP_PUSH, 5, OP_ADD, OP_PRINT,
  OP_DUP, OP_MUL, OP_PRINT,
  OP_PUSH, 0, OP_JNZ, 0,
  OP_DROP, OP_HALT
};

int main(void)
{
  uint64_t stack[16];
  unsigned op, steps;
  steps = run(prog_fact, stack);
  print_str("steps ");
  print_u64(steps);
  print_nl();
  steps = run(prog_mix, stack);
  print_str("steps ");
  print_u64(steps);
  print_nl();
  for (op = 0; op <= OP_COUNT; op++) {
    print_str(op_name(op));
    print_str(op % 7 == 6 ? "\n" : " ");
  }
  print_nl();
  return 0;
}
