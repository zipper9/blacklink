/*
 * Copyright (C) 2001-2017 Jacek Sieka, arnetheduck on gmail point com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#ifndef CLIENT_MANAGER_LISTENER_H_
#define CLIENT_MANAGER_LISTENER_H_

#include "forward.h"
#include "noexcept.h"

class Client;

class ClientManagerListener
{
	public:
		virtual ~ClientManagerListener() { }
		template<int I> struct X
		{
			enum { TYPE = I };
		};

		typedef X<0> UserConnected;
		typedef X<1> UserUpdated;
		typedef X<2> UserDisconnected;
		typedef X<3> IncomingSearch;
		typedef X<4> ClientConnected;
		typedef X<5> ClientUpdated;
		typedef X<6> ClientDisconnected;
		typedef X<7> ClientConnecting;
		typedef X<8> LoggedIn;

		enum SearchReply
		{
			SEARCH_MISS,
			SEARCH_PARTIAL_HIT,
			SEARCH_HIT
		};

		/** User online in at least one hub */
		virtual void on(UserConnected, const UserPtr&) noexcept { }
		virtual void on(UserUpdated, const OnlineUserPtr&) noexcept { }
		/** User offline in all hubs */
		virtual void on(UserDisconnected, const UserPtr&) noexcept { }

		virtual void on(IncomingSearch, int, const string&, const string&, const string&, SearchReply) noexcept { }
		virtual void on(ClientConnected, const Client*) noexcept { }
		virtual void on(ClientUpdated, const Client*) noexcept { }
		virtual void on(ClientDisconnected, const Client*) noexcept { }
		virtual void on(ClientConnecting, const Client*) noexcept { }
		virtual void on(LoggedIn, const Client*) noexcept { }
};

#endif // CLIENT_MANAGER_LISTENER_H_
