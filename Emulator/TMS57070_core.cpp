#include "TMS57070.h"
#include <cassert>

using namespace TMS57070;

//Decodes a load instruction and sets the ACC accordingly
//Returns pointer to the destination ACC
int24_t* Emulator::loadACCarith(ArithOperation operation) {
	int32_t result;
	//Where is the data destination?
	int24_t* dst = &ACC1;
	if (opcode1_flag4) {
		dst = &ACC2;
	}
	//Where is the data source?
	uint8_t src_code = opcode1 & 3;
	switch (src_code) {
	case 0:
		result = DMEM[dmemAddressing()].value;
		break;
	case 1:
		result = CMEM[cmemAddressing()].value;
		break;
	case 2:
		if (opcode1_flag8) {
			result = ACC2.value;
		} else {
			result = ACC1.value;
		}
		break;
	case 3:
		if (opcode1_flag8) {
			result = MACC2_delayed2.getUpper().value;
		} else {
			result = MACC1_delayed2.getUpper().value;
		}
		break;
	default:
		result = 0;
		assert(false); //Should not happen
	}

	switch (operation) {
	case ArithOperation::LoadUnsigned:
		if (result < 0) {
			result = ~result + 1;
		}
		break;
	case ArithOperation::Load:
		//Nothing
		break;
	case ArithOperation::TwosComplement:
		result = ~result + 1;
		break;
	case ArithOperation::OnesComplement:
		result = ~result;
		break;
	case ArithOperation::Increment:
		result++;
		break;
	case ArithOperation::Decrement:
		result--;
		break;
	default:
		assert(false);
		result = 0;
	}

	//Apply flags
	dst->value = processACCValue(result);

	tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);

	return dst;
}

//Returns pointer to the destination ACC
int24_t* Emulator::arith(ArithOperation operation) {
	//Where is the data destination?
	int24_t* dst = &ACC1;
	if (opcode1_flag4) {
		dst = &ACC2;
	}
	//Where is the data source?
	uint8_t src_code = opcode1 & 3;
	int24_t lhs{};
	int24_t rhs{};
	if ((opcode1 == 0x3C) || (opcode1 == 0x3D) || (opcode1 == 0x3E)) {
		//These instructions use CMEM and DMEM always
		lhs.value = DMEM[dmemAddressing()].value;
		rhs.value = CMEM[cmemAddressing()].value;
	} else { //Normal ALU instructions
		switch (src_code) {
		case 0: //DMEM op ACCx
			lhs.value = DMEM[dmemAddressing()].value;
			if (opcode1_flag8) {
				rhs.value = ACC2.value;
			} else {
				rhs.value = ACC1.value;
			}
			break;
		case 1: //DMEM op MACCx
			lhs.value = DMEM[dmemAddressing()].value;
			if (opcode1_flag8) {
				rhs.value = MACC2_delayed2.getUpper().value;
			} else {
				rhs.value = MACC1_delayed2.getUpper().value;
			}
			break;
		case 2: //CMEM op ACCx
			lhs.value = CMEM[cmemAddressing()].value;
			if (opcode1_flag8) {
				rhs.value = ACC2.value;
			} else {
				rhs.value = ACC1.value;
			}
			break;
		case 3: //CMEM op MACCx
			lhs.value = CMEM[cmemAddressing()].value;
			if (opcode1_flag8) {
				rhs.value = MACC2_delayed2.getUpper().value;
			} else {
				rhs.value = MACC1_delayed2.getUpper().value;
			}
			break;
		default:
			assert(false); //Should not happen
			lhs.value = 0;
			rhs.value = 0;
		}
	}

	int32_t result;
	switch (operation) {
	case ArithOperation::Add:
		result = lhs.value + rhs.value;
		break;
	case ArithOperation::Sub:
		result = lhs.value - rhs.value;
		break;
	case ArithOperation::And:
		result = lhs.value & rhs.value;
		break;
	case ArithOperation::Or:
		result = lhs.value | rhs.value;
		break;
	case ArithOperation::Xor:
		result = lhs.value ^ rhs.value;
		break;
	case ArithOperation::Cmp:
		//Quit early to avoid writing to ACC
		result = lhs.value - rhs.value;
		CR1.AOV = (result < INT24_MIN) || (result > INT24_MAX);
		CR1.ACCZ = result == 0;
		CR1.ACCN = result < 0;
		return nullptr; //This value doesn't get saved to ACC
		break;
	default:
		assert(false);
		result = 0;
	}

	//Set flags
	result = processACCValue(result);

	dst->value = result;
	return dst;
}

//Takes in a new ACC value as a result of a calculation and:
//applies saturation logic, truncates, and sets overflow flag
//returns the correct value to load
int32_t Emulator::processACCValue(int32_t acc) {
	if (CR1.AOVM) { //saturation logic on
		if (acc < INT24_MIN) {
			//Saturate at minimum
			tms_printf("processACCValue: saturating value %d (%X) at -ve\n", acc, acc);
			acc = INT24_MIN;
			CR1.AOV = 1;
		} else if (acc > INT24_MAX) {
			tms_printf("processACCValue: saturating value %d (%X) at +ve\n", acc, acc);
			acc = INT24_MAX;
			CR1.AOV = 1;
		}
	} else { //saturation logic off
		//nothing to do?
		//TODO: can acc overflow with sat. logic off?
		if ((acc < INT24_MIN) || (acc > INT24_MAX)) {
			CR1.AOV = 1;
		}
	}
	
	int24_t acc_i24{acc}; //Value is truncated here. Sign is re-calculated, not preserved

	CR1.ACCZ = acc_i24.value == 0;
	CR1.ACCN = acc_i24.value < 0;

	return acc_i24.value;
}

void Emulator::execPrimary() {
	opcode1 = insn >> 24;
	opcode1_flag4 = insn & 0x00400000;
	opcode1_flag8 = insn & 0x00800000;

	switch (opcode1) {
	case 0x00: //NOP
	case 0x01:
	case 0x02:
	case 0x03:
		break;

	case 0x4: //Load accumulator unsigned
	case 0x5:
	case 0x6:
	case 0x7:
		loadACCarith(ArithOperation::LoadUnsigned);
		break;

	case 0x8: //Load accumulator with 2's complement aka negate
	case 0x9:
	case 0xA:
	case 0xB:
		loadACCarith(ArithOperation::TwosComplement);
		break;

	case 0x0C: //Load accumulator with 1's complement
	case 0x0D:
	case 0x0E:
	case 0x0F:
		loadACCarith(ArithOperation::OnesComplement);
		break;

	case 0x10: //Load accumulator
	case 0x11:
	case 0x12:
	case 0x13:
		loadACCarith(ArithOperation::Load);
		break;

	case 0x14: //Increment and load accumulator
	case 0x15:
	case 0x16:
	case 0x17:
		loadACCarith(ArithOperation::Increment);
		break;

	case 0x18: //Decrement and load accumulator
	case 0x19:
	case 0x1A:
	case 0x1B:
		loadACCarith(ArithOperation::Decrement);
		break;

	case 0x1C:
	{ //SHACC shift accumulator
		int24_t* dst = &ACC1;
		if (opcode1_flag4) {
			dst = &ACC2;
		}
		int32_t value = dst->value;
		if (opcode1_flag8) {
			//shift left
			value = value << 1;
		} else {
			//Shift right
			value = value >> 1;
		}
		value = processACCValue(value);
		dst->value = value;
	} break;

	case 0x1D: //ZACC Zero accumulator (and something else)
		if (opcode1_flag8) {
			if (UNKNOWN_STRICT) {
				assert(false); //idk
			}
		} else {
			//ZACC zero accumulator
			int24_t* dst = &ACC1;
			if (opcode1_flag4) {
				dst = &ACC2;
			}
			dst->value = 0;
			processACCValue(dst->value); //Set flags
		}
		break;

	case 0x1E: //Load dual data from MACC into ACC
		if (opcode1_flag4) {
			if (UNKNOWN_STRICT) {
				assert(false); //idk
			}
		} else {
			MAC* MACx = &MACC1;
			if (opcode1_flag8) MACx = &MACC2;

			ACC2.value = MACx->getUpper().value;
			ACC1.value = MACx->getLower().value;
		}
		break;

	case 0x1F: //ZACC Zero accumulators (and divide)
		if (opcode1_flag8 && !opcode1_flag4) {
			//Division step on ACC2:ACC1 by DMEM. Repeat 24 times to get the quotient in ACC1
			//Subtract if the 24-bit (wrapped) difference is not negative, then shift ACC2:ACC1 left and shift in the result
			//Does not affect flags
			uint32_t acc1 = ACC1.value & 0xFFFFFF;
			uint32_t acc2 = ACC2.value & 0xFFFFFF;
			uint32_t divisor = DMEM[dmemAddressing()].value & 0xFFFFFF;
			uint32_t diff = (acc2 - divisor) & 0xFFFFFF;
			bool subtract = !(diff & 0x800000);
			if (subtract) {
				acc2 = diff;
			}
			ACC2.value = (acc2 << 1) | (acc1 >> 23);
			ACC1.value = (acc1 << 1) | (subtract ? 1 : 0);
		} else if (opcode1_flag8) {
			//1FC: same as 1F8 but the divisor comes from an internal ALU register (the last ADD/SUB/CMP/1F8 operand)
			if (UNKNOWN_STRICT) {
				assert(false); //Not implemented
			}
		} else if (opcode1_flag4) {
			//1F4: NOP
		} else {
			//ZACC zero accumulators
			ACC1.value = 0;
			ACC2.value = 0;
			processACCValue(0); //Set flags
		}
		break;

	case 0x20: //Add accumulator
	case 0x21:
	case 0x22:
	case 0x23:
	{
		int24_t* dst = arith(ArithOperation::Add);
		tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);
	} break;

	case 0x24: //Sub accumulator
	case 0x25:
	case 0x26:
	case 0x27:
	{
		int24_t* dst = arith(ArithOperation::Sub);
		tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);
	} break;

	case 0x28: //AND accumulator
	case 0x29:
	case 0x2A:
	case 0x2B:
	{
		int24_t* dst = arith(ArithOperation::And);
		tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);
	} break;

	case 0x2C: //OR accumulator
	case 0x2D:
	case 0x2E:
	case 0x2F:
	{
		int24_t* dst = arith(ArithOperation::Or);
		tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);
	} break;

	case 0x30: //XOR accumulator
	case 0x31:
	case 0x32:
	case 0x33:
	{
		int24_t* dst = arith(ArithOperation::Xor);
		tms_printf("Set ACC%d to %X\n", opcode1_flag4 + 1, dst->value);
	} break;

	case 0x34: //CMP compare
	case 0x35:
	case 0x36:
	case 0x37:
	{
		int24_t* dst = arith(ArithOperation::Cmp);
	} break;

	case 0x38: //Weird
	{
		MAC* MACx = &MACC1;
		if (opcode1_flag8) MACx = &MACC2;

		int24_t* ACCx = &ACC1;
		if (opcode1_flag4) ACCx = &ACC2;

		if ((MACx->getUpper().value >= 0x400000) || (MACx->getUpper().value < -0x400000)) {
			//do nothing
		} else {
			//Left-shift MACx and decrement ACCx
			MACx->shift(1);
			ACCx->value--;
			//TODO: apply flags
		}
	} break;

	case 0x39:
		if (opcode1_flag4) { //WRE
			//FIXME: write is not immediate and can clash with other XMEM operations
			XMEM[xmemAddressing(CMEM[cmemAddressing()].value)].value = DMEM[dmemAddressing()].value;
			tms_printf("External write. addr=%06X data=%06X PC=%X\n", xmemAddressing(CMEM[cmemAddressing()].value), DMEM[dmemAddressing()].value, PC.value);
		} else { //RDE
			XMEM_read_addr = xmemAddressing(CMEM[cmemAddressing()].value);
			tms_printf("External read. addr=%06X PC=%X\n", XMEM_read_addr, PC.value);
			switch (CR3.XBUS) {
			case 0: //4-bit
				XMEM_read_cycles = CR3.XWORD ? 21 : 15;
				break;
			case 1: //8-bit
				XMEM_read_cycles = CR3.XWORD ? 12 : 9;
				break;
			case 2: //12-bit
				XMEM_read_cycles = CR3.XWORD ? 9 : 0;
				break;
			case 3: //16-bit
				XMEM_read_cycles = CR3.XWORD ? 0 : 6;
				break;
			}
		}
		break;


	case 0x3A: //NOP
	case 0x3B:
		break;

	case 0x3C: //ADD CMEM + DMEM
		if (opcode1_flag8) {
			arith(ArithOperation::Sub);
		} else {
			arith(ArithOperation::Add);
		}
		break;
	case 0x3D: //AND bitwise CMEM AND DMEM
		if (opcode1_flag8) {
			arith(ArithOperation::Or);
		} else {
			arith(ArithOperation::And);
		}
		break;
	case 0x3E: //XOR bitwise CMEM AND DMEM
		if (opcode1_flag8) {
			arith(ArithOperation::Cmp);
		} else {
			arith(ArithOperation::Xor);
		}
		break;

	case 0x3F: //NOP
		break;

	/* Opcodes 40 - 6F: multiplications and MACs
	Flag 4 selects the destination MACC, and flag 8 negates the product

	It is possible to determine the operands and signs for these instructions by looking at the
	opcode bitwise, but it is more performant for each to have its own case statement and avoid
	the if statements.
	*/

	case 0x40: //Multiply ACC1 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC1, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x41: //Multiply ACC2 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC2, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x42: //Multiply DMEM by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x43: //Multiply DMEM by MACLO
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], MACLO, MACSigns::SS, opcode1_flag8);
	} break;
	case 0x44: //Multiply ACC1 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC1, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x45: //Multiply ACC2 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC2, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x46: //Multiply DMEM by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x47: //Multiply DMEM by unsigned MACLO
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], MACLO, MACSigns::SU, opcode1_flag8);
	} break;
	case 0x48: //Multiply unsigned ACC1 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC1, CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x49: //Multiply unsigned ACC2 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC2, CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x4A: //Multiply unsigned DMEM by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x4B: //Multiply unsigned DMEM by MACLO
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], MACLO, MACSigns::US, opcode1_flag8);
	} break;
	case 0x4C: //Multiply unsigned ACC1 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC1, CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;
	case 0x4D: //Multiply unsigned ACC2 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(ACC2, CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;
	case 0x4E: //Multiply unsigned DMEM by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;
	case 0x4F: //Multiply unsigned DMEM by unsigned MACLO
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->multiply(DMEM[dmemAddressing()], MACLO, MACSigns::UU, opcode1_flag8);
	} break;
	
	case 0x50: //MAC ACC1 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x51: //MAC ACC2 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x52: //MAC DMEM by ACC1
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::SS, opcode1_flag8);
	} break;
	case 0x53: //MAC DMEM by ACC2
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::SS, opcode1_flag8);
	} break;
	case 0x54: //MAC ACC1 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x55: //MAC ACC2 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x56: //MAC DMEM by unsigned ACC1
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::SU, opcode1_flag8);
	} break;
	case 0x57: //MAC DMEM by unsigned ACC2
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::SU, opcode1_flag8);
	} break;
	case 0x58: //MAC unsigned ACC1 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x59: //MAC unsigned ACC2 by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x5A: //MAC unsigned DMEM by ACC1
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::US, opcode1_flag8);
	} break;
	case 0x5B: //MAC unsigned DMEM by ACC2
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::US, opcode1_flag8);
	} break;
	case 0x5C: //MAC unsigned ACC1 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;
	case 0x5D: //MAC unsigned ACC2 by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;
	case 0x5E: //MAC unsigned DMEM by unsigned ACC1
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::UU, opcode1_flag8);
	} break;
	case 0x5F: //MAC unsigned DMEM by unsigned ACC2
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::UU, opcode1_flag8);
	} break;
	
	case 0x60: //Multiply ACC1 by CMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x61: //Multiply ACC2 by CMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x62: //Multiply DMEM by ACC1 (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::SS, opcode1_flag8);
	} break;
	case 0x63: //Multiply DMEM by ACC2 (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::SS, opcode1_flag8);
	} break;
	case 0x64: //Multiply ACC1 by unsigned CMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(ACC1, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x65: //Multiply ACC2 by unsigned CMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(ACC2, CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x66: //Multiply DMEM by unsigned ACC1 (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], ACC1, MACSigns::SU, opcode1_flag8);
	} break;
	case 0x67: //Multiply DMEM by unsigned ACC2 (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], ACC2, MACSigns::SU, opcode1_flag8);
	} break;
	
	case 0x68: //NOP
	case 0x69:
	case 0x6A:
	case 0x6B:
		break;

	case 0x6C: //MAC DMEM by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x6D: //MAC DMEM by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;
	case 0x6E: //MAC unsigned DMEM by CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::US, opcode1_flag8);
	} break;
	case 0x6F: //MAC unsigned DMEM by unsigned CMEM
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::UU, opcode1_flag8);
	} break;

	case 0x70: //Multiply CMEM with DMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SS, opcode1_flag8);
	} break;
	case 0x71: //Multiply unsigned CMEM with DMEM (and accumulate shifted MAC)
	{
		MAC* MACx = opcode1_flag4 ? &MACC2 : &MACC1;
		//Shift MAC right by 24
		if (CR1.MASM == 0) {
			MACx->shift(-24);
		}
		MACx->mac(DMEM[dmemAddressing()], CMEM[cmemAddressing()], MACSigns::SU, opcode1_flag8);
	} break;

	case 0x72: //SHMAC shift MACC
	{
		MAC* MACx = &MACC1;
		if (opcode1_flag4) MACx = &MACC2;

		if (opcode1_flag8) { //Left shift
			MACx->shift(1);
		} else { //Right shift
			MACx->shift(-1);
		}
	} break;

	case 0x73: //Zero MACC (and something else)
		if (opcode1_flag8) {
			if (UNKNOWN_STRICT) {
				assert(false); //idk
			}
		} else {
			//Zero MACC
			MAC* MACx = &MACC1;
			if (opcode1_flag4) MACx = &MACC2;

			MACx->set(0);
		}
		break;

	case 0x74: //Zero both MACCs (and something else)
		if (opcode1_flag8 || opcode1_flag4) {
			if (UNKNOWN_STRICT) {
				assert(false); //idk
			}
		} else {
			//Zero MACCs
			MACC1.set(0);
			MACC2.set(0);
			//Pipeline delay is not incurred because the MAC unit is not involved
			MACC1_delayed1.set(MACC1);
			MACC2_delayed1.set(MACC2);
		}
		break;

	case 0x75: //NOP
	case 0x76:
	case 0x77:
		break;

	case 0x78:
	case 0x79: //Load MAC high and clear
		if (opcode1_flag4) {
			MACC2.setLower(0);
		} else {
			MACC1.setLower(0);
		}
		//Let this fall through to set MAC high
	case 0x7A:
	case 0x7B: //Load MAC high
	case 0x7C:
	case 0x7D: //Load MAC low
	{
		int24_t load_word{};
		if ((opcode1 & 0x1) == 0) { //Instructions 78, 7A, 7C: DMEM and ACC1
			if (opcode1_flag8) {
				load_word.value = ACC1.value;
			} else {
				load_word.value = DMEM[dmemAddressing()].value;
			}
		} else { //Instructions 79, 7B, 7D: CMEM and ACC2
			if (opcode1_flag8) {
				load_word.value = ACC2.value;
			} else {
				load_word.value = CMEM[cmemAddressing()].value;
			}
		}
		if (opcode1 < 0x7C) { //load MAC high
			if (opcode1_flag4) {
				MACC2.setUpper(load_word.value);
			} else {
				MACC1.setUpper(load_word.value);
			}
		} else { //load MAC low
			if (opcode1_flag4) {
				MACC2.setLower(load_word.value);
			} else {
				MACC1.setLower(load_word.value);
			}
		}
		//Pipeline delay is not incurred because the MAC unit is not involved
		if (opcode1_flag4) {
			MACC2_delayed1.set(MACC2);
		} else {
			MACC1_delayed1.set(MACC1);
		}
	} break;

	case 0x7E: //NOP
	case 0x7F:
		break;

	case 0xC1: //Load register with immediate
		switch ((insn >> 16) & 0xFF) {
		case 0x00: addr_regs_pipeline.single_ptr = &DA.one;    addr_regs_pipeline.single_value.value = insn; break;
		case 0x08: addr_regs_pipeline.single_ptr = &DA.two;    addr_regs_pipeline.single_value.value = insn; break;
		case 0x10: addr_regs_pipeline.single_ptr = &DIR.one;   addr_regs_pipeline.single_value.value = insn; break;
		case 0x18: addr_regs_pipeline.single_ptr = &DIR.two;   addr_regs_pipeline.single_value.value = insn; break;
		case 0x20: addr_regs_pipeline.single_ptr = &CA.one;    addr_regs_pipeline.single_value.value = insn; break;
		case 0x28: addr_regs_pipeline.single_ptr = &CA.two;    addr_regs_pipeline.single_value.value = insn; break;
		case 0x30: addr_regs_pipeline.single_ptr = &CIR.one;   addr_regs_pipeline.single_value.value = insn; break;
		case 0x38: addr_regs_pipeline.single_ptr = &CIR.two;   addr_regs_pipeline.single_value.value = insn; break;
		case 0x40: //LIRAE
			if (!CR1.ACCN) {
				addr_regs_pipeline.single_ptr = &CA.one;
				addr_regs_pipeline.single_value.value = insn;
			}
			break;
		case 0x48: //LIRAE
			if (!CR1.ACCN) {
				addr_regs_pipeline.single_ptr = &CA.two;
				addr_regs_pipeline.single_value.value = insn;
			}
			break;
		default:
			if (UNKNOWN_STRICT) {
				assert(false); //unknown
			}
			break;
		}
		break;

	case 0xC2: //Load DA imm
		addr_regs_pipeline.dual_ptr = &DA;
		addr_regs_pipeline.dual_value.one.value = insn & 0xFFF;
		addr_regs_pipeline.dual_value.two.value = (insn >> 12) & 0xFFF;
		break;
	case 0xC3: //Load DIR imm
		addr_regs_pipeline.dual_ptr = &DIR;
		addr_regs_pipeline.dual_value.one.value = insn & 0xFFF;
		addr_regs_pipeline.dual_value.two.value = (insn >> 12) & 0xFFF;
		break;
	case 0xC4: //Load CA imm
		addr_regs_pipeline.dual_ptr = &CA;
		addr_regs_pipeline.dual_value.one.value = insn & 0xFFF;
		addr_regs_pipeline.dual_value.two.value = (insn >> 12) & 0xFFF;
		break;
	case 0xC5: //Load CIR imm
		addr_regs_pipeline.dual_ptr = &CIR;
		addr_regs_pipeline.dual_value.one.value = insn & 0xFFF;
		addr_regs_pipeline.dual_value.two.value = (insn >> 12) & 0xFFF;
		break;
	case 0xC6: //Load CA imm if above or equal
		if (!CR1.ACCN) {
			addr_regs_pipeline.dual_ptr = &CA;
			addr_regs_pipeline.dual_value.one.value = insn & 0xFFF;
			addr_regs_pipeline.dual_value.two.value = (insn >> 12) & 0xFFF;
		}
		break;

	case 0xC7: //Set DMEM circular registers
		DOFF.value = insn;
		DCIRC.value = insn >> 12;
		break;
	case 0xC8: //Set CMEM circular registers
		COFF.value = insn;
		CCIRC.value = insn >> 12;
		break;

	case 0xCA: //Load ACC1 imm
		ACC1.value = insn;
		processACCValue(ACC1.value); //Set flags
		break;
	case 0xCB: //Load ACC2 imm
		ACC2.value = insn;
		processACCValue(ACC2.value); //Set flags
		break;
	case 0xCC: //Load CR0 imm
		CR0.value = insn;
		break;
	case 0xCD: //Load CR1 imm
		CR1.value = insn;
		update_mac_modes(); //MAC modes are changed here, so must be updated
		break;
	case 0xCE: //Load CR2 imm
	{
		//Handle flag behaviour
		cr2_t temp{};
		temp.value = insn;
		uint8_t flagsToClear = temp.bytes[0] & CR2.bytes[0]; //Only clear flags that are common to both the input value and current value
		temp.bytes[0] = CR2.bytes[0] ^ flagsToClear; //Erase common bits
		CR2.value = temp.value;
	} break;
	case 0xCF: //Load CR3 imm
		CR3.value = insn;
		break;

	case 0xE0: //RPTK repeat next instruction
		RPTC = insn >> 16;
		rep_start_PC.value = PC.value;
		rep_end_PC.value = PC.value;
		insn_cycles = RPTC ? 1 : 2; //A repeat count of 0 costs an extra cycle
		break;
	case 0xE2: //RPTK by ACC1
		RPTC = ACC1.value;
		rep_start_PC.value = PC.value;
		rep_end_PC.value = PC.value;
		insn_cycles = RPTC ? 3 : 4; //A repeat count of 0 costs an extra cycle
		break;
	case 0xE3: //RPTK by ACC2
		RPTC = ACC2.value;
		rep_start_PC.value = PC.value;
		rep_end_PC.value = PC.value;
		insn_cycles = RPTC ? 3 : 4; //A repeat count of 0 costs an extra cycle
		break;
	case 0xE4: //RTPB repeat block
		RPTC = insn >> 16;
		rep_start_PC.value = PC.value;
		rep_end_PC.value = insn;
		if (rep_end_PC.value == PC.value) {
			RPTC = 0; //RPTB cannot do a single-instruction loop
		}
		break;

	case 0xEC: //RET
		assert(SP != 0); //Stack underflow!
		SP--;
		PC.value = stack[SP].value;
		insn_cycles = 2;
		break;
	case 0xEE: //RETI
		assert(SP != 0); //Stack underflow!
		SP--;
		PC.value = stack[SP].value;
		CR2.FREE = 1;
		RPTC = 0;
		insn_cycles = 2; //Not measured. Assumed to be the same as RET
		break;

	case 0xF0: //Jmp
	case 0xF1: //Conditional jumps
	case 0xF2:
	case 0xF3:
	case 0xF4:
	case 0xF5:
	case 0xF6:
	case 0xF7:
	case 0xF8: //Call
	case 0xF9: //Conditional call
	case 0xFA:
	case 0xFB:
	case 0xFC:
	case 0xFD:
	case 0xFE:
	case 0xFF:
		execJmp();
		break;

	default:
		tms_printf("Unhandled 1st instruction: %08X\n", insn);
		if (UNKNOWN_STRICT) {
			printf("Unhandled 1st instruction: %08X\n", insn); //always print if we hit the assert
			assert(false);
		}
		break;
	}
}

void Emulator::execSecondary() {
	opcode2 = (insn >> 16) & 0x3F;
	opcode2_flag4 = insn & 0x00004000;
	opcode2_flag8 = insn & 0x00008000;
	opcode2_args = (insn >> 14) & 3; //This encompasses the above 2 flags

	switch (opcode2) {
	case 0x00: //NOP
		break;

	case 0x01: //Save ACCx to MEM
		if (opcode2_flag4) {
			//ACC2
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = ACC2.value;
			} else {
				DMEM[dmemAddressing()].value = ACC2.value;
			}
		} else {
			//ACC1
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = ACC1.value;
			} else {
				DMEM[dmemAddressing()].value = ACC1.value;
			}
		}
		break;
	case 0x02: //Save MACC high to MEM
		if (opcode2_flag4) {
			//MACC2
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = MACC2_delayed2.getUpper().value;
			} else {
				DMEM[dmemAddressing()].value = MACC2_delayed2.getUpper().value;
			}
		} else {
			//MACC1
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = MACC1_delayed2.getUpper().value;
			} else {
				DMEM[dmemAddressing()].value = MACC1_delayed2.getUpper().value;
			}
		}
		break;
	case 0x03: //Save MACC low to MEM
		if (opcode2_flag4) {
			//MACC2
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = MACC2_delayed2.getLower().value;
			} else {
				DMEM[dmemAddressing()].value = MACC2_delayed2.getLower().value;
			}
		} else {
			//MACC1
			if (opcode2_flag8) {
				CMEM[cmemAddressing()].value = MACC1_delayed2.getLower().value;
			} else {
				DMEM[dmemAddressing()].value = MACC1_delayed2.getLower().value;
			}
		}
		break;
	case 0x04: //Load DA from ACC
		addr_regs_pipeline.single_ptr = opcode2_flag8 ? &DA.two : &DA.one;
		addr_regs_pipeline.single_value.value = opcode2_flag4 ? ACC2.value : ACC1.value;
		break;
	case 0x05: //Load CA from ACC
		addr_regs_pipeline.single_ptr = opcode2_flag8 ? &CA.two : &CA.one;
		addr_regs_pipeline.single_value.value = opcode2_flag4 ? ACC2.value : ACC1.value;
		break;
	case 0x06: //Load dual from CMEM
	{
		//Load: (arg = 0-3) DA, DIR, CA, DIR
		uint32_t value = CMEM[cmemAddressing()].value;
		switch (opcode2_args) {
		case 0: addr_regs_pipeline.dual_ptr = &DA; break;
		case 1: addr_regs_pipeline.dual_ptr = &DIR; break;
		case 2: addr_regs_pipeline.dual_ptr = &CA; break;
		case 3: addr_regs_pipeline.dual_ptr = &CIR; break;
		}
		addr_regs_pipeline.dual_value.one.value = value & 0xFFF;
		addr_regs_pipeline.dual_value.two.value = (value >> 12) & 0xFFF;
	} break;
	case 0x07: //Save dual to CMEM
		switch (opcode2_args) {
		case 0: //Save DA
			CMEM[cmemAddressing()].value = DA.two.value << 12 | DA.one.value;
			break;
		case 1: //Save DIR
			CMEM[cmemAddressing()].value = DIR.two.value << 12 | DIR.one.value;
			break;
		case 2: //Save CA
			CMEM[cmemAddressing()].value = CA.two.value << 12 | CA.one.value;
			break;
		case 3: //Save CIR
			CMEM[cmemAddressing()].value = CIR.two.value << 12 | CIR.one.value;
			break;
		}
		break;
	case 0x08: //Dereference CMEM ptr to DMEM addressing register
		if (opcode2_flag4) { //If 4 set, store in incrementing register
			addr_regs_pipeline.single_ptr = opcode2_flag8 ? &DIR.two : &DIR.one;
		} else {
			addr_regs_pipeline.single_ptr = opcode2_flag8 ? &DA.two : &DA.one;
		}
		addr_regs_pipeline.single_value.value = CMEM[cmemAddressing()].value;
		break;
	case 0x09: //Dereference CMEM ptr to CMEM addressing register
		if (opcode2_flag4) { //If 4 set, store in incrementing register
			addr_regs_pipeline.single_ptr = opcode2_flag8 ? &CIR.two : &CIR.one;
		} else {
			addr_regs_pipeline.single_ptr = opcode2_flag8 ? &CA.two : &CA.one;
		}
		addr_regs_pipeline.single_value.value = CMEM[cmemAddressing()].value;
		break;

	case 0x0A: //Save addressing register to CMEM
	case 0x0B: //Save addressing register to CMEM
	{
		uint12_t* reg = nullptr;
		if (opcode2 == 0x0A) { //DMEM addressing regs
			switch (opcode2_args) {
			case 0: reg = &DA.one; break;
			case 1: reg = &DIR.one; break;
			case 2: reg = &DA.two; break;
			case 3: reg = &DIR.two; break;
			}
		} else { //CMEM addressing regs
			switch (opcode2_args) {
			case 0: reg = &CA.one; break;
			case 1: reg = &CIR.one; break;
			case 2: reg = &CA.two; break;
			case 3: reg = &CIR.two; break;
			}
		}
		assert(reg != nullptr);
		CMEM[cmemAddressing()].value = reg->value;
	} break;

	case 0x0C:
	case 0x0D:
	case 0x0E:
	case 0x0F:
		if (opcode2_flag4) { //Load DMEM to audio output
			int32_t value = DMEM[dmemAddressing()].value;
			if (opcode2 == 0x0C) {
				if (opcode2_flag8) { //right channel
					AX1R.value = value;
					sample_out_cb(Channel::out_1R, AX1R.value);
				} else { //left channel
					AX1L.value = value;
					sample_out_cb(Channel::out_1L, AX1L.value);
				}
			} else if (opcode2 == 0xD) {
				if (opcode2_flag8) { //right channel
					AX2R.value = value;
					sample_out_cb(Channel::out_2R, AX2R.value);
				} else { //left channel
					AX2L.value = value;
					sample_out_cb(Channel::out_2L, AX2L.value);
				}
			} else if (opcode2 == 0xE) {
				if (opcode2_flag8) { //right channel
					AX3R.value = value;
					sample_out_cb(Channel::out_3R, AX3R.value);
				} else { //left channel
					AX3L.value = value;
					sample_out_cb(Channel::out_3L, AX3L.value);
				}
			}
		} else { //Store audio input to DMEM
			int32_t value = 0; //0 for non-existent inputs
			if (opcode2 == 0x0C) {
				if (opcode2_flag8) { //right channel
					value = AR1R.value;
				} else { //left channel
					value = AR1L.value;
				}
			} else if (opcode2 == 0xD) {
				if (opcode2_flag8) { //right channel
					value = AR2R.value;
				} else { //left channel
					value = AR2L.value;
				}
			}
			DMEM[dmemAddressing()].value = value;
		}
		break;

	case 0x18:
		if (opcode2_flag8) { //right channel
			if (opcode2_flag4) {
				AX1R.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_1R, AX1R.value);
			} else {
				AX1R.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_1R, AX1R.value);
			}
		} else { //left channel
			if (opcode2_flag4) {
				AX1L.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_1L, AX1L.value);
			} else {
				AX1L.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_1L, AX1L.value);
			}
		}
		break;
	case 0x19:
		if (opcode2_flag8) { //right channel
			if (opcode2_flag4) {
				AX2R.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_2R, AX2R.value);
			} else {
				AX2R.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_2R, AX2R.value);
			}
		} else { //left channel
			if (opcode2_flag4) {
				AX2L.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_2L, AX2L.value);
			} else {
				AX2L.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_2L, AX2L.value);
			}
		}
		break;
	case 0x1A:
		if (opcode2_flag8) { //right channel
			if (opcode2_flag4) {
				AX3R.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_3R, AX3R.value);
			} else {
				AX3R.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_3R, AX3R.value);
			}
		} else { //left channel
			if (opcode2_flag4) {
				AX3L.value = MACC2_delayed2.getUpper().value;
				sample_out_cb(Channel::out_3L, AX3L.value);
			} else {
				AX3L.value = MACC1_delayed2.getUpper().value;
				sample_out_cb(Channel::out_3L, AX3L.value);
			}
		}
		break;

	case 0x20:
		switch (opcode2_args) {
		case 0: //Write DMEM to T
			T.value = DMEM[dmemAddressing()].value;
			break;
		case 1: //Write T to GMEM
			if (UNKNOWN_STRICT) {
				assert(false); //Not implemented
			}
			break;
		case 2: //Save XRD to DMEM
			DMEM[dmemAddressing()].value = XRD.value;
			break;
		case 3:
			if (UNKNOWN_STRICT) {
				assert(false); //Broken/idk
			}
			break;
		}
		break;

	case 0x21:
		switch (opcode2_args) {
		case 0: //Decrement DOFF and increment GOFF
			if (DOFF.value == 0) {
				DOFF.value = DCIRC.value;
			} else {
				DOFF.value--;
			}
			GOFF.value++;
			break;
		case 1: //BRDE Background ReaD External

			break;
		case 2: //Reset GMEM circular offset
			GOFF.value = 0;
			break;
		case 3: //DRAM refresh
			//do nothing
			break;
		}
		break;

	case 0x22: //Save CMEM to CR
		switch (opcode2_args) {
		case 0:
			CR0.value = CMEM[cmemAddressing()].value;
			tms_printf("CR0 set to %06X\n", CR0.value);
			break;
		case 1:
			CR1.value = CMEM[cmemAddressing()].value;
			update_mac_modes();
			tms_printf("CR1 set to %06X\n", CR1.value);
			break;
		case 2:
			CR2.value = CMEM[cmemAddressing()].value;
			tms_printf("CR2 set to %06X\n", CR2.value);
			break;
		case 3:
			CR3.value = CMEM[cmemAddressing()].value;
			tms_printf("CR3 set to %06X\n", CR3.value);
			break;
		}
		break;
	case 0x23: //Save CR to CMEM
		switch (opcode2_args) {
		case 0:
			CMEM[cmemAddressing()].value = CR0.value;
			tms_printf("CR0 is %06X\n", CR0.value);
			break;
		case 1:
			CMEM[cmemAddressing()].value = CR1.value;
			tms_printf("CR1 is %06X\n", CR1.value);
			break;
		case 2:
			CMEM[cmemAddressing()].value = CR2.value;
			tms_printf("CR2 is %06X\n", CR2.value);
			break;
		case 3:
			CMEM[cmemAddressing()].value = CR3.value;
			tms_printf("CR3 is %06X\n", CR3.value);
			break;
		}
		break;

	case 0x26: //Load HIR with a value from C/DMEM
		if (opcode2_flag8) {
			HIR.value = CMEM[cmemAddressing()].value;
		} else {
			HIR.value = DMEM[dmemAddressing()].value;
		}
		break;

	case 0x27: //Handle circular memory
		if (!opcode2_flag4 && opcode2_flag8) {
			if (COFF.value == 0) {
				COFF.value = CCIRC.value;
			} else {
				COFF.value--;
			}
			if (DOFF.value == 0) {
				DOFF.value = DCIRC.value;
			} else {
				DOFF.value--;
			}

			XOFF--;
			GOFF.value++;
			CA.two.value = 0;
			DA.two.value = 0;
		}
		break;

	case 0x28:
		CR1.MASM = opcode2_args;
		break;
	case 0x29: //MAC shifter mode
		CR1.MOSM = opcode2_args;
		update_mac_modes();
		break;
	case 0x2A: //MAC rounder mode
	case 0x2B:
		CR1.MRDM = opcode2_args + (opcode2 == 0x2B ? 4 : 0);
		update_mac_modes();
		break;
	case 0x2C:
		if (opcode2_flag8) {
			//Clear overflow bits
			if (opcode2_flag4) {
				//MAC overflow bits
				CR1.MOV = 0;
				CR1.MOVL = 0;
			} else {
				//ACC overflow bits
				CR1.AOV = 0;
				CR1.AOVL = 0;
			}
		} else {
			CR2.FREE = opcode2_flag4;
		}
		break;
	case 0x2D:
		if (opcode2_flag8) {
			CR1.MOVM = opcode2_flag4;
		} else {
			CR1.AOVM = opcode2_flag4;
		}
		break;
	case 0x2E:
		if (opcode2_flag8) {
			CR1.LCMEM = opcode2_flag4;
		} else {
			CR1.LDMEM = opcode2_flag4;
		}
		break;

	case 0x30:
	case 0x31:
	case 0x32:
	case 0x33:
		DMEM[dmemAddressing()].value = XRD.value;
		if (ext_bus_in_cb) {
			XRD.value = ext_bus_in_cb(CMEM[cmemAddressing()].value);
		}
		break;

	case 0x34: //Load noise source
		if (opcode2_flag8) {
			//Seemingly broken
			if (UNKNOWN_STRICT) {
				assert(false);
			}
		} else {
			using_noise = true;
			DMEM[dmemAddressing()].value = opcode2_flag4 ? NOISE2 : NOISE1;
		}
		
		break;
	
	case 0x38:
	case 0x39:
	case 0x3A:
	case 0x3B:
		if (ext_bus_out_cb) {
			ext_bus_out_cb(DMEM[dmemAddressing()].value, CMEM[cmemAddressing()].value);
		}
		break;

	default:
		tms_printf("Unhandled 2nd instruction: %08X\n", insn);
		if (UNKNOWN_STRICT) {
			printf("Unhandled 2nd instruction: %08X\n", insn); //Always print if we hit the assert
			assert(false);
		}
		break;
	}
}

void Emulator::execClass2() {
	uint32_t original_insn = insn;

	//Class 2 instrucs simply are two of the primary instructions. One is from the range 00 - 3F (executed second).
	//The other is from the range 40 - 7F (executed first, though they are mostly pipelined multiplications)
	//The two argument bits are shifted over. Thus, we can construct a primary instruction out of the class2-specific parts

	//Isolate argument, add 0x40 to convert to primary instruction opcode, then shift into position
	uint32_t translated_primary_instruction = ((insn & 0x003FC000) + 0x00400000) << 8;

	insn &= 0x00003FFF; //Keep addressing stuff
	insn |= translated_primary_instruction; //Merge in translated instruction
	execPrimary();

	//Delete the first bit which makes this a class 2 instruction, so that it can be properly parsed by execPrimary
	insn = original_insn & 0x7FFFFFFF;
}

//Returns CMEM address specified by the current instruction
uint32_t Emulator::cmemAddressing() {
	uint8_t mode = (insn >> 12) & 3;
	bool ca_switch;
	uint32_t addr = 0;

	switch (mode) {
	case 0:
		//bad
		break;
	case 1:
		//Indirect
		ca_switch = insn & 0x00000800;
		if (ca_switch) {
			addr = CA.two.value;
		} else {
			addr = CA.one.value;
		}
		break;
	case 2:
		//Direct
		addr = insn & 0x1FF;
		break;
	case 3:
		//Indirect
		ca_switch = insn & 0x00000100;
		if (ca_switch) {
			addr = CA.two.value;
		} else {
			addr = CA.one.value;
		}
		break;
	default:
		assert(false); //Should not happen
	}

	return cmemAddressing(addr);
}
//Returns raw CMEM address of a requested CMEM address
uint32_t Emulator::cmemAddressing(uint16_t addr) {
	if (!CR1.LCMEM) {
		//This circular memory wrapping behaviour is not totally accurate (for cases when COFF > CCIRC), but it is more intuitive this way
		if (addr <= CCIRC.value) {
			addr += COFF.value;
			if (addr > CCIRC.value) { //Within the circular region, wrap the address
				addr -= CCIRC.value + 1;
			}
		} else {
			addr += COFF.value;
		}
	}

	if (CR1.EXT && CR1.EXTMEM) { //CMEM is 512 words
		addr &= 0x1FF;
	} else { //CMEM is 256 words
		addr &= 0xFF;
	}

	if (addr == 0x38) {
		//printf("Instruction at %X accessed CMEM 38\n", PC.value);
	}

	return addr;
}

//Returns DMEM address specified by the current instruction
uint32_t Emulator::dmemAddressing() {
	uint8_t mode = (insn >> 12) & 3;
	bool ca_switch;
	uint32_t addr = 0;

	switch (mode) {
	case 0:
		//bad
		break;
	case 1:
		//Direct
		addr = insn & 0x1FF;
		break;
	case 2:
	case 3:
		//Indirect
		ca_switch = insn & 0x00000800;
		if (ca_switch) {
			addr = DA.two.value;
		} else {
			addr = DA.one.value;
		}
		break;
	default:
		assert(false); //Should not happen
	}

	return dmemAddressing(addr);
}
//Returns raw DMEM address of a requested DMEM address
uint32_t Emulator::dmemAddressing(uint16_t addr) {
	if (!CR1.LDMEM) {
		//This circular memory wrapping behaviour is not totally accurate (for cases when DOFF > DCIRC), but it is more intuitive this way
		if (addr <= DCIRC.value) {
			addr += DOFF.value;
			if (addr > DCIRC.value) { //Within the circular region, wrap the address
				addr -= DCIRC.value + 1;
			}
		} else {
			addr += DOFF.value;
		}
	}

	if (CR1.EXT && !CR1.EXTMEM) { //DMEM is 512 words
		addr &= 0x1FF;
	} else { //DMEM is 256 words
		addr &= 0xFF;
	}

	return addr;
}

uint32_t Emulator::xmemAddressing(uint32_t addr) {
	uint32_t xmem_size;
	switch (CR3.XBUS) {
	default:
	case 0: xmem_size = 0x4000; break;
	case 1: xmem_size = 0x8000; break;
	case 2: xmem_size = 0x10000; break;
	case 3: xmem_size = 0x10000; break;
	}
	if (CR3.XWORD) {
		xmem_size = xmem_size >> 1;
	}
	xmem_size--; //Convert size to bit mask
	return (addr + XOFF) & xmem_size;
}

//Handle any jmp/call instruction
void Emulator::execJmp() {
	//Get the two nibbles after the first one. A jump instruction may be 0xF1800045 - in this case we want '18'
	//Also AND with 7F to give jumps (0xF0 based) and calls (0xF8 based) the same conditions
	uint8_t args = (insn >> (4 + 16)) & 0x7C;

	bool is_call = opcode1 >= 0xF8;
	bool condition_pass = false;
	uint16_t target_address = insn;

	switch (args) {
	case 0x00: //Unconditional
		condition_pass = true;
		break;
	case 0x08: //Unconditional indirect
		condition_pass = true;
		target_address = ACC1.value;
		break;
	case 0x0C: //Unconditional indirect
		condition_pass = true;
		target_address = ACC2.value;
		break;
	case 0x10: //if zero
		condition_pass = CR1.ACCZ;
		break;
	case 0x18: //if not zero
		condition_pass = !CR1.ACCZ;
		break;
	case 0x20: //if greater than zero
		condition_pass = !(CR1.ACCZ || CR1.ACCN);
		break;
	case 0x28: //if less than zero
		condition_pass = CR1.ACCN;
		break;
	case 0x30: //if ACC overflow
		condition_pass = CR1.AOV;
		break;
	case 0x38: //if ACC latched overflow - CR1 bit 1
		condition_pass = CR1.AOVL;
		break;
	case 0x40: //if MACC overflow - CR1 bit 4
		condition_pass = CR1.MOV;
		break;
	case 0x48: //if MAC latched overflow - CR1 bit 5
		condition_pass = CR1.MOVL;
		break;
	case 0x50: //if MAC range overflow - CR1 bit 6
		condition_pass = CR1.MOVR;
		break;
	case 0x58: //if BIO low
		condition_pass = BIO;
		break;
	default:
		if (UNKNOWN_STRICT) {
			assert(false); //Unhandled jump type
		}
		break;
	}

	//Conditional jumps/calls take the same time whether or not they are taken
	if (args == 0x00) {
		insn_cycles = 2; //Unconditional
	} else if (args == 0x08 || args == 0x0C) {
		insn_cycles = 4; //Unconditional and indirect
	} else {
		insn_cycles = 3; //Conditional
	}

	if (condition_pass) {
		if (is_call) {
			assert(SP != 4); //Stack overflow!
			stack[SP].value = PC.value;
			SP++;
		}

		PC.value = target_address;

		if (is_call) {
			tms_printf("Calling %03X\n", PC.value);
		} else {
			tms_printf("Jumping to %03X\n", PC.value);
		}
	}
}

void Emulator::execPostIncrements() {
	const uint8_t addrMode = (insn >> 12) & 3;
	const uint8_t nibble2 = (insn >> 8) & 0xF; //Often referred to as 'i' in my notes
	const uint8_t nibble1 = (insn >> 4) & 0xF; //Often referred to as 'z' in my notes

	//DA control
	if (addrMode & 2) {
		uint12_t* DAx = &DA.one;
		if (nibble2 & 8) { //Use DA2
			DAx = &DA.two;
		}
		if (nibble2 & 4) {
			//Increment with incrementing register
			uint12_t* DIRx = &DIR.one;
			if (nibble2 & 2) {
				//Use other incrementing register
				DIRx = &DIR.two;
			}
			DAx->value += DIRx->value;
		} else {
			if (nibble2 & 2) {
				//Increment
				DAx->value++;
			}
		}
	}

	//CA control
	if (addrMode == 1) {
		uint12_t* CAx = &CA.one;
		if (nibble2 & 8) { //Use CA2
			CAx = &CA.two;
		}
		if (nibble2 & 4) {
			//Increment with incrementing register
			uint12_t* CIRx = &CIR.one;
			if (nibble2 & 2) {
				//Use other incrementing register
				CIRx = &CIR.two;
			}
			CAx->value += CIRx->value;
		} else {
			if (nibble2 & 2) {
				//Increment
				CAx->value++;
			}
		}
	} else if (addrMode == 3) {
		uint12_t* CAx = &CA.one;
		if (nibble2 & 1) { //Use CA2
			CAx = &CA.two;
		}
		if (nibble1 & 8) {
			//Increment with incrementing register
			uint12_t* CIRx = &CIR.one;
			if (nibble1 & 4) {
				//Use other incrementing register
				CIRx = &CIR.two;
			}
			CAx->value += CIRx->value;
		} else {
			if (nibble1 & 4) {
				//Increment
				CAx->value++;
			}
		}
	}
}