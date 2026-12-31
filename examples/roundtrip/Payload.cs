// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Runtime.CompilerServices;

namespace RoundTrip
{
    public static class Payload
    {
        // Implemented in host.c. There is no native library name in the IL.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern int Twice(int value);

        private static readonly int Bias;

        static Payload()
        {
            Bias = 1;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static T Identity<T>(T value)
        {
            return value;
        }

        public static int Transform(int input)
        {
            if (input < 0)
                throw new ArgumentOutOfRangeException("input");
            return Twice(Identity(input + Bias));
        }
    }
}
