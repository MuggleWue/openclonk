/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
 * Copyright (c) 2013-2016, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */
#include "C4Include.h"
#include "network/C4Network2Discover.h"

#include <chrono>

// *** C4Network2IODiscoverBase
//
// Quick discovery guide, originally by Luchs:
//
// All engines in network mode join a multicast group (defined by C4NetDiscoveryAddress) and listen
// for IPv4 broadcasts on the same port.
//
// Engines searching for a game ("client") send a single byte c = 3 to that multicast group and to
// the broadcast address of each network. This happens regularly while on the network list.
//
// Engines hosting a game (when going into the lobby) send a byte c = 4 plus their reference server
// port the same way. Additionally, they listen for the c = 3 bytes and will reply with another
// c = 4, to the network and also directly to the client: Wi-Fi repeats lost packets only if they
// are sent to a single device.
//
// iPhones and iPads neither send nor receive multicasts and broadcasts without a permission that Apple
// gives only on request. They send these bytes to every address in the network instead, which the other
// engines cannot tell from a broadcast. As an iPhone does not hear the search of others either, it
// repeats its c = 4 regularly while it hosts a game.
//
// The client then asks the reference server for the game. The reference tells the release of the
// host, so games of other releases are listed, but cannot be joined.

struct C4Network2IODiscoverReply
{
	char c;
	uint16_t Port;
};

#ifdef OC_PLATFORM_IOS
const bool C4NetSendToEachAddress = true;
#else
const bool C4NetSendToEachAddress = false;
#endif
const int C4NetSendToEachInterval = 10; // seconds; a few hundred tiny packets each time

bool C4Network2IODiscoverBase::Init(uint16_t iPort)
{
	// Reuse address
	C4NetIOSimpleUDP::SetReUseAddress(true);
	// Regular init (bind to port)
	if (!C4NetIOSimpleUDP::Init(iPort))
		return false;
	iDiscoveryPort = iPort;
	// Join the multicast group, with loopback for other engines on this device
	DiscoveryAddr.SetAddress(C4NetDiscoveryAddress);
	DiscoveryAddr.SetPort(iPort);
	fMulticast = C4NetIOSimpleUDP::InitBroadcast(&DiscoveryAddr) && C4NetIOSimpleUDP::SetMCLoopback(true);
	fBroadcast = C4NetIOSimpleUDP::AllowBroadcast();
	// One of them is enough
	if (!fMulticast && !fBroadcast)
	{
		// (keeps the error, unlike Close)
		std::string error = GetError() ? GetError() : "";
		Close();
		SetError(error.c_str());
		return false;
	}
	ResetError();
	return true;
}

bool C4Network2IODiscoverBase::SendToLocalNetwork(const void *pData, size_t iSize)
{
	bool fSent = fMulticast && Send(C4NetIOPacket(pData, iSize, false, DiscoveryAddr));
	// Get the addresses each time, because the device may have changed to another network
	if (fBroadcast)
		for (const auto &host : GetBroadcastAddresses())
			if (Send(C4NetIOPacket(pData, iSize, false, C4NetIO::addr_t(host, iDiscoveryPort).AsIPv6())))
				fSent = true;
	if (C4NetSendToEachAddress && SendToEachAddress(pData, iSize))
		fSent = true;
	return fSent;
}

bool C4Network2IODiscoverBase::SendToEachAddress(const void *pData, size_t iSize)
{
	const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	if (now < iNextSendToEach) return fSentToEach;
	const auto hosts = GetNeighborAddresses();
	bool fSent = false;
	// The system may drop some packets if there are too many at once, so start somewhere else each time
	const size_t first = iFirstAddress += 97;
	for (size_t i = 0; i < hosts.size(); ++i)
		if (Send(C4NetIOPacket(pData, iSize, false, C4NetIO::addr_t(hosts[(first + i) % hosts.size()], iDiscoveryPort).AsIPv6())))
			fSent = true;
	// Without success (no Wi-Fi yet, or the player is still being asked for permission), try again next time
	iNextSendToEach = fSent ? now + C4NetSendToEachInterval : 0;
	fSentToEach = fSent;
	return fSent;
}

// *** C4Network2IODiscover

void C4Network2IODiscover::OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO)
{
	// discovery?
	if (fEnabled && rPacket.getSize() == 1 && rPacket.getStatus() == 3)
	{
		C4Network2IODiscoverReply Reply = { 4, iRefServerPort };
		Send(C4NetIOPacket(&Reply, sizeof(Reply), false, rPacket.getAddr()));
		Announce();
	}
}

bool C4Network2IODiscover::Announce()
{
	// Announce our presence
	C4Network2IODiscoverReply Reply = { 4, iRefServerPort };
	return SendToLocalNetwork(&Reply, sizeof(Reply));
}

bool C4Network2IODiscover::Execute(int iMaxTime, pollfd *fds)
{
	if (C4NetSendToEachAddress && fEnabled && C4TimeMilliseconds::Now() >= tNextAnnounce)
	{
		Announce();
		tNextAnnounce = C4TimeMilliseconds::Now() + C4NetSendToEachInterval * 1000;
	}
	return C4Network2IODiscoverBase::Execute(iMaxTime, fds);
}

C4TimeMilliseconds C4Network2IODiscover::GetNextTick(C4TimeMilliseconds tNow)
{
	if (!C4NetSendToEachAddress) return C4Network2IODiscoverBase::GetNextTick(tNow);
	return fEnabled ? tNextAnnounce : tNow + 1000;
}

// *** C4Network2IODiscoverClient

void C4Network2IODiscoverClient::OnPacket(const class C4NetIOPacket &rPacket, C4NetIO *pNetIO)
{
	// discovery?
	if (rPacket.getSize() == sizeof(C4Network2IODiscoverReply) && rPacket.getStatus() == 4)
	{
		// save discovered address (replies can arrive on several interfaces)
		const C4Network2IODiscoverReply *pReply = reinterpret_cast<const C4Network2IODiscoverReply *>(rPacket.getData());
		C4NetIO::addr_t addr = rPacket.getAddr();
		addr.SetPort(pReply->Port);
		if (iDiscoverCount < C4NetMaxDiscover && std::find(Discovers, Discovers + iDiscoverCount, addr) == Discovers + iDiscoverCount)
			Discovers[iDiscoverCount++] = addr;
	}
}

bool C4Network2IODiscoverClient::StartDiscovery()
{
	// Discovery byte
	char c = 3;
	return SendToLocalNetwork(&c, sizeof(c));
}

bool C4Network2IODiscoverClient::PopDiscover(C4NetIO::addr_t &Discover)
{
	// Discovers left?
	if (!getDiscoverCount())
		return false;
	// Return one
	Discover = Discovers[--iDiscoverCount];
	return true;
}
