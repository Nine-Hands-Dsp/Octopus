#pragma once
// v1.18.132 : profils CubeSuite (.fcp) envoyés au pédalier M-VAVE Chocolate Plus depuis Octopus.
//
// Protocole de CubeSuite (FootCtrlPlus), relevé dans CubeSuite.exe V2.8.10 :
//  - le fichier .fcp (23 646 octets) est la mémoire de réglages du pédalier : « Import » de CubeSuite l'envoie tel quel,
//    commande 4, adresse 0, par blocs de 1024 octets (adresse = position dans le fichier) ;
//  - bloc = 00 59 | 22 | L L 00 (L = n + 8) | cmd | adr (4 octets) | n (3 octets) | données | ~somme(cmd..données) ;
//  - chaque paquet part en SysEx : F0, paquet codé 8 -> 7 bits (flux de bits, poids faible d'abord), F7 ;
//  - le pédalier répond à chaque bloc par 8 octets (même codage) : octet 2 = 0 (accusé), octet 6 = 0 si tout va bien.
// Le port MIDI de sortie du pédalier est ouvert directement (il ne doit pas être activé en sortie dans REAPER) ;
// son entrée l'est aussi si REAPER la laisse libre (accusés de réception), sinon les blocs partent à intervalle fixe.
#include <juce_audio_devices/juce_audio_devices.h>
#include "NineHandsFolder.h"

namespace Chocolate
{
    inline juce::File profileFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile (nhd::folderName()).getChildFile ("Octopus").getChildFile ("Chocolate");
    }
    inline juce::Array<juce::File> profiles()
    {
        auto list = profileFolder().findChildFiles (juce::File::findFiles, false, "*.fcp");
        struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
        ByName cmp; list.sort (cmp);
        return list;
    }
    constexpr int kFileSize = 23646;            // taille d'un export FootCtrlPlus de CubeSuite

    // ------------------------------------------------------------------ codage
    inline juce::MemoryBlock packet (juce::uint8 cmd, juce::uint32 addr, const juce::uint8* d, int n)
    {
        juce::MemoryBlock b;
        auto put = [&] (int v) { const juce::uint8 c = (juce::uint8) v; b.append (&c, 1); };
        put (0x00); put (0x59); put (0x22);
        const int len = n + 8;
        put (len & 0xff); put ((len >> 8) & 0xff); put ((len >> 16) & 0xff);
        put (cmd);
        for (int i = 0; i < 4; ++i) put ((int) ((addr >> (8 * i)) & 0xff));
        put (n & 0xff); put ((n >> 8) & 0xff); put ((n >> 16) & 0xff);
        b.append (d, (size_t) n);
        juce::uint8 sum = 0;
        auto* p = static_cast<const juce::uint8*> (b.getData());
        for (size_t i = 6; i < b.getSize(); ++i) sum = (juce::uint8) (sum + p[i]);
        put ((juce::uint8) ~sum);
        return b;
    }
    inline juce::MemoryBlock pack7 (const juce::MemoryBlock& in)        // 8 -> 7 bits, poids faible d'abord
    {
        juce::MemoryBlock out;
        juce::uint32 acc = 0; int bits = 0;
        auto* p = static_cast<const juce::uint8*> (in.getData());
        for (size_t i = 0; i < in.getSize(); ++i)
        {
            acc |= (juce::uint32) p[i] << bits; bits += 8;
            while (bits >= 7) { const juce::uint8 c = (juce::uint8) (acc & 0x7f); out.append (&c, 1); acc >>= 7; bits -= 7; }
        }
        if (bits > 0) { const juce::uint8 c = (juce::uint8) (acc & 0x7f); out.append (&c, 1); }
        return out;
    }
    inline juce::MemoryBlock unpack7 (const juce::uint8* p, int n)
    {
        juce::MemoryBlock out;
        juce::uint32 acc = 0; int bits = 0;
        for (int i = 0; i < n; ++i)
        {
            acc |= (juce::uint32) (p[i] & 0x7f) << bits; bits += 7;
            if (bits >= 8) { const juce::uint8 c = (juce::uint8) (acc & 0xff); out.append (&c, 1); acc >>= 8; bits -= 8; }
        }
        return out;
    }

    // ------------------------------------------------------------------ ports
    inline bool looksLikePedal (const juce::String& name)
    {
        for (auto* k : { "footctrl", "chocolate", "m-vave", "mvave", "m vave", "cuvave", "cube" })
            if (name.containsIgnoreCase (k)) return true;
        return false;
    }
    // port choisi (nom) ou, à défaut, le premier qui ressemble au pédalier
    inline juce::MidiDeviceInfo findOutput (const juce::String& wanted)
    {
        const auto outs = juce::MidiOutput::getAvailableDevices();
        if (wanted.isNotEmpty()) for (auto& d : outs) if (d.name == wanted) return d;
        for (auto& d : outs) if (looksLikePedal (d.name)) return d;
        return {};
    }

    // ------------------------------------------------------------------ envoi (un seul à la fois, thread à part)
    class Loader : private juce::Thread, private juce::MidiInputCallback
    {
    public:
        static Loader& get() { static Loader l; return l; }
        ~Loader() override { stopThread (4000); }

        bool busy() const { return isThreadRunning(); }
        // texte à afficher sur la ligne d'état ; change de numéro à chaque nouveau message
        juce::String status (int& serial) const { const juce::ScopedLock sl (lock); serial = statusSerial; return statusText; }

        juce::String start (const juce::File& f, const juce::String& portName)
        {
            if (busy()) return "The pedal is already being loaded";
            juce::MemoryBlock mb;
            if (! f.loadFileAsData (mb) || mb.getSize() == 0) return "Cannot read " + f.getFileName();
            if ((int) mb.getSize() != kFileSize)
                return f.getFileName() + " is not a Chocolate Plus (FootCtrlPlus) export of CubeSuite";
            const auto dev = findOutput (portName);
            if (dev.identifier.isEmpty()) return "Pedal MIDI port not found : choose it in MIDI > Chocolate > MIDI port";
            data = mb; file = f; port = dev;
            startThread();
            return {};
        }

    private:
        Loader() : juce::Thread ("Octopus Chocolate loader") {}

        void say (const juce::String& s) { const juce::ScopedLock sl (lock); statusText = s; ++statusSerial; }

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        {
            if (! m.isSysEx()) return;
            const auto d = unpack7 (m.getSysExData(), m.getSysExDataSize());
            auto* p = static_cast<const juce::uint8*> (d.getData());
            if (d.getSize() == 8 && p[0] == 0x00 && p[1] == 0x59 && p[2] == 0)
            {
                ackStatus.store (p[6]);
                ackEvent.signal();
            }
        }

        void run() override
        {
            auto out = juce::MidiOutput::openDevice (port.identifier);
            if (out == nullptr)
            {
                say ("MIDI port " + port.name + " is busy : turn its OUTPUT off in REAPER (Preferences > MIDI Devices)");
                return;
            }
            std::unique_ptr<juce::MidiInput> in;
            for (auto& d : juce::MidiInput::getAvailableDevices())
                if (d.name == port.name || (looksLikePedal (d.name) && looksLikePedal (port.name)))
                    if ((in = juce::MidiInput::openDevice (d.identifier, this)) != nullptr) { in->start(); break; }
            bool acks = in != nullptr;                         // REAPER garde souvent l'entrée : envoi à intervalle fixe

            const int total = (int) data.getSize(), chunk = 1024;
            auto* src = static_cast<const juce::uint8*> (data.getData());
            const auto name = file.getFileNameWithoutExtension();
            for (int pos = 0, k = 0; pos < total && ! threadShouldExit(); pos += chunk, ++k)
            {
                const int n = juce::jmin (chunk, total - pos);
                const auto pk = pack7 (packet (4, (juce::uint32) pos, src + pos, n));
                ackEvent.reset(); ackStatus.store (-1);
                out->sendMessageNow (juce::MidiMessage::createSysExMessage (pk.getData(), (int) pk.getSize()));
                say ("Chocolate : loading " + name + "  " + juce::String ((pos + n) * 100 / total) + " %");
                if (acks)
                {
                    if (! ackEvent.wait (k == 0 ? 1500 : 4000))
                    {
                        if (k == 0) acks = false;              // pas de réponse lisible : on continue à intervalle fixe
                        else { say ("Chocolate : no answer from the pedal (block " + juce::String (k + 1) + ")"); return; }
                    }
                    else if (ackStatus.load() != 0) { say ("Chocolate : the pedal refused the data (error " + juce::String (ackStatus.load()) + ")"); return; }
                }
                if (! acks) wait (250);
            }
            if (in != nullptr) in->stop();
            if (! threadShouldExit()) say ("Chocolate : " + name + " loaded" + (acks ? "" : " (sent)"));
        }

        juce::CriticalSection lock;
        juce::String statusText;
        int statusSerial = 0;
        juce::MemoryBlock data;
        juce::File file;
        juce::MidiDeviceInfo port;
        juce::WaitableEvent ackEvent;
        std::atomic<int> ackStatus { -1 };
    };
}
