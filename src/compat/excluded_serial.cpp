#include "SERIAL.H"
#include "excluded_units.h"

short SerialPort::WriteSerialData(LPCVOID, short)
{
    rr95_excluded_transport("SerialPort::WriteSerialData");
    return 0;
}

int SerialPort::ReadSerialBuffer(void *, int)
{
    rr95_excluded_transport("SerialPort::ReadSerialBuffer");
    return 0;
}
