#include "Arduino.h"
#include "Sequencer.h"

void Sequencer::initialize(uint8_t ch, uint8_t stepCount, uint8_t beatCount, OutputController *outputControl, GlobalVariable *globalObj)
{
	// initialization routine that runs during setup
	Serial.println("Initializing Sequencer Object");
	this->channel = ch;
	this->pattern = 0;
	this->stepCount = stepCount;
	this->beatCount = beatCount;
	this->clockDivision = 4;
	this->swingX100 = 50;
	this->monophonic = true;
	this->outputControl = outputControl;
	this->globalObj = globalObj;
};

void Sequencer::initNewSequence(uint8_t pattern, uint8_t ch)
{
	// Serial.println("*&*&*&*& Initializing pattern: " + String(pattern) + " channel: " + String(ch));

	this->stepCount = 16;
	this->firstStep = 0;
	this->beatCount = 4;
	this->swingX100 = 50;
	this->quantizeKey = 0;
	this->quantizeMode = 0b1111111111111111;
	this->quantizeScale = 12;
	this->quantize_is_edo_scale = true;
	this->pattern = pattern;
	this->channel = ch;
	this->clockDivision = 4;
	this->gpio_reset = 0;
	this->gpio_skipstep = 0;
	this->skipStepCount = 4;
	this->cv_arptypemod = 0;
	this->gpio_gatemute = 0;
	this->gpio_randompitch = 0;
	this->randomHigh = 6;
	this->randomLow = 6;
	this->cv_arpspdmod = 0;
	this->cv_arpoctmod = 0;
	this->cv_arpintmod = 0;
	this->cv_pitchmod = 0;
	this->cv_gatemod = 0;
	this->cv_glidemod = 0;
	this->muteGate = 0;
	this->muteCV1 = 0;
	this->muteCV2 = 0;
	this->fill = 0;
	this->skipNextNoteTrigger = 0;
	this->tieFlag = 0;
	this->transpose = 0;
	for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
	{
		this->initializeStep(stepNum);
	}

	outputControl->clearVelocityOutput(ch);
};

void Sequencer::initializeStep(uint8_t stepNum)
{
	if (stepNum > MAX_STEPS_PER_SEQUENCE)
	{
		return;
	}
	this->setStepPitch(stepNum, DEFAULT_PITCH0_VAL, 0);
	this->stepData[stepNum].pitch[1] = 0;
	this->stepData[stepNum].pitch[2] = 0;
	this->stepData[stepNum].pitch[3] = 0;
	this->stepData[stepNum].chord = 0;
	this->stepData[stepNum].gateType = DEFAULT_GATETYPE;
	this->stepData[stepNum].gateLength = 3;
	this->stepData[stepNum].arpType = 0;
	this->stepData[stepNum].arpOctave = 1;
	this->stepData[stepNum].arpSpdNum = 1;
	this->stepData[stepNum].arpSpdDen = 2;
	this->stepData[stepNum].glide = 0;
	this->stepData[stepNum].beatDiv = 4;
	this->stepData[stepNum].velocity = DEFAULT_VELOCITY;
	this->stepData[stepNum].velocityType = DEFAULT_VELTYPE;
	this->stepData[stepNum].cv2speed = DEFAULT_CV2SPEED;
	this->stepData[stepNum].cv2offset = DEFAULT_CV2OFFSET;
	this->stepData[stepNum].noteStatus = AWAITING_TRIGGER;
	this->stepData[stepNum].arpStatus = 0;
	this->stepData[stepNum].notePlaying = 0;
	this->stepData[stepNum].framesRemaining = 0;
}

bool Sequencer::hasData()
{
	for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
	{
		if (this->stepData[stepNum].pitch[0] != DEFAULT_PITCH0_VAL)
		{
			return true;
		};
		if (this->stepData[stepNum].gateType != DEFAULT_GATETYPE)
		{
			return true;
		};
		if (this->stepData[stepNum].velocityType != DEFAULT_VELTYPE)
		{
			return true;
		};
		if (this->stepData[stepNum].velocity != DEFAULT_VELOCITY)
		{
			return true;
		};
		if (this->stepData[stepNum].cv2speed != DEFAULT_CV2SPEED)
		{
			return true;
		};
		if (this->stepData[stepNum].cv2offset != DEFAULT_CV2OFFSET)
		{
			return true;
		};
	}
	return false;
}

bool Sequencer::toggleMute(uint8_t index)
{
	switch (index)
	{
	case 0:
		this->muteGate = !muteGate;

		if (muteGate)
		{
			for (int stepNum = 0; stepNum < (firstStep + stepCount) && stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
			{
				if (stepNum == activeStep)
				{
					break;
				}
				stepData[stepNum].noteStatus = AWAITING_TRIGGER;
				stepData[stepNum].arpStatus = 0;
			}
			outputControl->allNotesOff(channel);
			//outputControl->clearVelocityOutput(channel);
		}

		return muteGate;
		break;
	case 1:
		this->muteCV1 = !muteCV1;
		return muteCV1;
		break;
	case 2:
		this->muteCV2 = !muteCV2;
		outputControl->clearVelocityOutput(channel);
		return muteCV2;
		break;
	}
	return false;
};

uint16_t Sequencer::getStepPitch(uint8_t step, uint8_t index)
{ //read step pitch, which is stored as dac_code, and present it as an EDO pitch based on current scale quantization
	uint16_t test = globalObj->quantize_edo_dac_code_to_scale_degree(stepData[step].pitch[index], this->quantizeScale);
	// Serial.printf("%d    %d\n", test, stepData[step].pitch[index]);
	return test;
};

void Sequencer::setStepPitch(uint8_t step, uint16_t pitch, uint8_t index)
{ //read in scale degree and save step data as dac_code, so it can be remapped to any other EDO
	stepData[step].pitch[index] = globalObj->convert_edo_scale_degree_to_dac_code(pitch, quantizeScale);
	Serial.println("step: " + String(step) + " pitch: " + String(pitch) + " index: " + String(index) + " set pitch: " + String(stepData[step].pitch[index]));
};

void Sequencer::setGateLength(uint8_t step, uint8_t length)
{
	stepData[step].gateLength = length;
};

void Sequencer::setBeatCount(uint16_t beatCountNew)
{
	beatCount = beatCountNew;
};

void Sequencer::setGateType(uint8_t step, uint8_t gate)
{
	stepData[step].gateType = gate;
}

void Sequencer::setStepVelocity(uint8_t step, uint8_t velocity)
{
	stepData[step].velocity = velocity;
};

void Sequencer::setStepGlide(uint8_t step, uint8_t glideTime)
{
	stepData[step].glide = glideTime;
}

int Sequencer::positive_modulo(int i, int n)
{
	return (i % n + n) % n;
}

void Sequencer::gateInputTrigger(uint8_t inputNum)
{
	if (inputNum == channel + 5)
	{
		return; //don't let a channel reset or y axis itself.
	}
	if (gpio_reset == inputNum)
	{
		this->clockReset(true);
	}

	if (gpio_skipstep == inputNum)
	{
		if (globalObj->playing)
		{
			this->skipStep(skipStepCount);
		}
	}
};

void Sequencer::randomize(uint8_t parameter)
{
	uint8_t highval;

	switch (parameter)
	{
	case RANDOMIZE_PARAM_PITCHGATE:
		highval = min_max(globalObj->randomizeLow + 12 * globalObj->randomizeSpan, 0, 127);

		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			this->setStepPitch(stepNum, globalObj->generateRandomNumber(globalObj->randomizeLow, highval), 0);
			this->stepData[stepNum].gateType = globalObj->generateRandomNumber(0, 2);
			this->stepData[stepNum].gateLength = globalObj->generateRandomNumber(1, 10);
		}
		break;
	case RANDOMIZE_PARAM_PITCH:
		highval = min_max(globalObj->randomizeLow + 12 * globalObj->randomizeSpan, 0, 127);
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			this->setStepPitch(stepNum, globalObj->generateRandomNumber(globalObj->randomizeLow, highval), 0);
		}
		break;
	case RANDOMIZE_PARAM_GATE:
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			this->stepData[stepNum].gateType = globalObj->generateRandomNumber(0, 2);
			this->stepData[stepNum].gateLength = globalObj->generateRandomNumber(1, 10);
			;
		}
		break;
	case RANDOMIZE_PARAM_CV2_TYPE:
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			if (globalObj->randomize_cv2_type == 0)
			{
				if (globalObj->randomize_cv2_type_include_skip)
				{
					this->stepData[stepNum].velocityType = globalObj->generateRandomNumberIncludeZero(4, 7);
				}
				else
				{
					this->stepData[stepNum].velocityType = globalObj->generateRandomNumber(4, 7);
				}
			}
			else
			{
				if (globalObj->randomize_cv2_type_include_skip)
				{
					this->stepData[stepNum].velocityType = globalObj->generateRandomNumberIncludeZero(8, 14);
				}
				else
				{
					this->stepData[stepNum].velocityType = globalObj->generateRandomNumber(8, 14);
				}
			}
		}
		// CV2 type values are based on the velTypeArray listed below
		//  velTypeArray[] = { "skip","trigger","quantized", "voltage","Env Decay","Env Attack","Env AR","Env ASR","LFO Sine","LFO Tri","LFO Square", "LFO RndSq", "LFO SawUp","LFO SawDn","LFO S+H" };
		break;
	case RANDOMIZE_PARAM_CV2_SPEED:
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			uint8_t randomNum = globalObj->generateRandomNumber(globalObj->randomize_cv2_speedmin, globalObj->randomize_cv2_speedmax);
			if (globalObj->randomize_cv2_speedsync)
			{
				this->stepData[stepNum].cv2speed = randomNum - (randomNum % (64 / globalObj->randomize_cv2_speedsync));
			}
			else
			{
				this->stepData[stepNum].cv2speed = randomNum;
			}
		}
		break;

	case RANDOMIZE_PARAM_CV2_AMPLITUDE:
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			this->stepData[stepNum].velocity = globalObj->generateRandomNumber(globalObj->randomize_cv2_amplitude_min, globalObj->randomize_cv2_amplitude_max);
		}
		break;

	case RANDOMIZE_PARAM_CV2_OFFSET:
		for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
		{
			this->stepData[stepNum].cv2offset = globalObj->generateRandomNumber(globalObj->randomize_cv2_offset_min, globalObj->randomize_cv2_offset_max);
		}
		break;
	}
}

void Sequencer::skipStep(uint8_t count)
{
	//Serial.println("skipStep: " + String(count) + "\tppqPulseIndex: "+ String(ppqPulseIndex) + "\tpulsesPerBeat: " + String(pulsesPerBeat) + "\t" );
	if (count == 0)
	{
		count = random(1, 16);
	}
	// uint16_t oldPpqPulseIndex = ppqPulseIndex;
	// ppqPulseIndex = (ppqPulseIndex + count*pulsesPerBeat/clockDivision) % (pulsesPerBeat*stepCount/clockDivision );
	// for(int stepNum = 0; stepNum < stepCount; stepNum++){
	//   stepData[stepNum].framesRemaining += oldPpqPulseIndex-ppqPulseIndex;
	// }
	// Signed offset from firstStep; the play range may wrap past step 63.
	int offset = (activeStep - firstStep + MAX_STEPS_PER_SEQUENCE) % MAX_STEPS_PER_SEQUENCE;
	switch (playMode)
	{
	case PLAY_REVERSE:
		offset -= count;
		break;
	case PLAY_PENDULUM:
		if (pendulumSwitch)
		{
			offset += count;
		}
		else
		{
			offset -= count;
		}
		break;
	default:
		offset += count;
		break;
	}

	int32_t framesToSubtract = getStepLength() * count;

	activeStep = (firstStep + (offset % stepCount + stepCount) % stepCount) % MAX_STEPS_PER_SEQUENCE;
	for (int stepNum = 0; stepNum < MAX_STEPS_PER_SEQUENCE; stepNum++)
	{

		if (framesToSubtract >= stepData[stepNum].framesRemaining)
		{
			stepData[stepNum].framesRemaining = 0;
		}
		else
		{
			stepData[stepNum].framesRemaining -= framesToSubtract;
		}
	}
}

void Sequencer::jumpToStep(uint8_t stepNum)
{
	//  Serial.println("skipStep: " + String(count) + "\tppqPulseIndex: "+ String(ppqPulseIndex) + "\tpulsesPerBeat: " + String(pulsesPerBeat) + "\t" );

	uint16_t oldPpqPulseIndex = ppqPulseIndex;
	ppqPulseIndex = clockDivisionNum() * stepNum * pulsesPerBeat / clockDivisionDen();
	for (int stepNum = 0; stepNum < stepCount; stepNum++)
	{
		stepData[stepNum].framesRemaining += ppqPulseIndex;
	}
}

void Sequencer::stoppedTrig(uint8_t stepNum, bool onOff, bool gate)
{

	if (onOff)
	{
		//  Serial.println("Stopped trig note on");
		// if (quantizeMode > 0){
		// 	stepData[stepNum].notePlaying = quantizePitch(stepData[stepNum].pitch[0], quantizeKey, quantizeMode, 1);
		// } else {

		stepData[stepNum].notePlaying = globalObj->quantize_edo_dac_code_to_scale_degree(stepData[stepNum].pitch[0], quantizeScale);
		stepData[stepNum].notePlaying = globalObj->quantize_edo_scale_degree_to_key(stepData[stepNum].notePlaying, this->quantizeKey, this->quantizeMode, this->quantizeScale, 0);

		//	outputControl->noteOff(channel, stepData[stepNum].notePlaying, false );
		stepData[stepNum].notePlaying += this->transpose;

		outputControl->noteOn(channel, stepNum, stepData[stepNum].notePlaying, stepData[stepNum].velocity, stepData[stepNum].velocityType, stepData[stepNum].cv2speed, stepData[stepNum].cv2offset, stepData[stepNum].glide, gate, 0, quantizeScale, quantizeMode, quantizeKey, muteCV1, stepData[stepNum].stepStartFrame, true);

	}
	else
	{
		//Serial.println("Stopped trig note off");
		outputControl->noteOff(channel, stepData[stepNum].notePlaying, true);
		//stepData[stepNum].noteStatus = AWAITING_TRIGGER;
		//stepData[stepNum].arpStatus = 0;
	}
};

uint8_t Sequencer::getArpSpeedNumerator(uint8_t stepNum)
{
	return stepData[stepNum].arpSpdNum;
};
uint8_t Sequencer::getArpSpeedDenominator(uint8_t stepNum)
{
	return stepData[stepNum].arpSpdDen;
	// if (arpSpeedModulation[stepNum] > 0)
	// {
	// 	return stepData[stepNum].arpSpdDen * arpSpeedModulation[stepNum];
	// }
	// else
	// {
	// 	return stepData[stepNum].arpSpdDen;
	// }
};

uint16_t Sequencer::getArpCount(uint8_t stepNum)
{
	uint16_t arpCount;

	if (arpTypeModulated[stepNum] == ARPTYPE_OFF)
	{
		arpCount = 0;
	}
	else
	{
		arpCount = ((stepData[stepNum].gateLength+1) * getArpSpeedDenominator(stepNum) / getArpSpeedNumerator(stepNum)) / 4 -1;
	}

	return arpCount;
}

void Sequencer::noteShutOff(uint8_t stepNum, bool gateOff)
{
	//shut off any other notes that might still be playing.
	//Serial.println("shutting step " + String(stepNum) + " off");
	if (stepData[stepNum].noteStatus == CURRENTLY_PLAYING)
	{
		outputControl->noteOff(channel, stepData[stepNum].notePlaying, gateOff);
	}
}

void Sequencer::setPlayRange(uint8_t first, uint8_t last)
{
	stepCount = abs(last - first) + 1;
	if (first < last)
	{
		firstStep = first + notePage * 16;
		playMode = PLAY_FORWARD;
	}
	else
	{
		firstStep = last + notePage * 16;
		playMode = PLAY_REVERSE;
	}
	skipNextNoteTrigger = true;
};
